// Los dos modelos de M3 (assets/models/), leídos como los leerá el juego: el .mzasset que
// exporta y cocina el build.
//
// El cocinador ya revisa que cada cáscara sea cerrada y manifold. Aquí se revisa lo que él no
// puede saber: las medidas en metros, hacia dónde mira cada modelo, y que cada cáscara sea
// convexa. Lo último es una regla de estos dos assets y no del cocinador: con cáscaras
// convexas, ningún plano da un contorno dentro de otro, que es lo que la tapa de M3 todavía no
// sabe cerrar. Un modelo cóncavo es válido.

#include "mz/cooker/mesh.h"
#include "mz/cooker/slicing.h"
#include "mz/core/asset_format.h"
#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/test/assets.h"
#include "mz/test/files.h"
#include "test_files.h"
#include "test_meshes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::cooker::find_shells;
using mz::cooker::mesh_data;
using mz::cooker::weld_positions;
using mz::core::mesh_submesh;
using mz::core::mesh_vertex;
using mz::core::plane;
using mz::core::section_kind;
using mz::core::vec3;
using mz::test::cube;
using mz::test::cubes;
using mz::test::section_as;

// 0,01 mm: mucho más que el redondeo de un float en una sala de 9 m (~0,0005 mm), y mucho
// menos que cualquier detalle de un modelo.
constexpr float tolerance = 1e-5F;

// --- La convexidad -------------------------------------------------------------------------

// Cuántos triángulos tienen un vértice de su propia cáscara delante. Una cáscara cerrada, con
// las caras hacia afuera, es convexa si toda entera queda detrás del plano de cada una de sus
// caras: con 0, todas lo son. Compara cada triángulo con cada vértice, O(n²): alcanza para
// modelos de este tamaño.
std::size_t concave_triangles(std::span<const mesh_vertex> vertices,
                              std::span<const std::uint32_t> indices,
                              std::span<const std::uint32_t> shells) {
    std::size_t count = 0;
    for (std::size_t t = 0; t < indices.size(); t += 3) {
        const vec3 a = vertices[indices[t]].m_position;
        const vec3 b = vertices[indices[t + 1]].m_position;
        const vec3 c = vertices[indices[t + 2]].m_position;
        const plane face = plane::through_point(normalize(cross(b - a, c - a)), a);
        const std::uint32_t shell = shells[indices[t]];

        bool in_front = false;
        for (std::size_t v = 0; v < vertices.size(); ++v) {
            in_front = in_front || (shells[v] == shell &&
                                    signed_distance(face, vertices[v].m_position) > tolerance);
        }
        count += in_front ? 1 : 0;
    }
    return count;
}

std::size_t concave_triangles(const mesh_data &mesh) {
    const auto shells = find_shells(mesh.m_indices, weld_positions(mesh.m_vertices));
    return concave_triangles(mesh.m_vertices, mesh.m_indices, shells.m_vertex_shells);
}

// Un cubo de 2 m con la cara de −Z cambiada por cuatro triángulos que se juntan en su centro,
// corrido `depth` metros hacia adentro.
mesh_data dented_cube(float depth) {
    mesh_data mesh = cube();
    mz::test::remove_last_face(mesh);
    const auto center = static_cast<std::uint32_t>(mesh.m_vertices.size());
    for (const vec3 position :
         {vec3{0.0F, 0.0F, -1.0F + depth}, vec3{1.0F, -1.0F, -1.0F}, vec3{-1.0F, -1.0F, -1.0F},
          vec3{-1.0F, 1.0F, -1.0F}, vec3{1.0F, 1.0F, -1.0F}}) {
        mesh.m_vertices.push_back(mz::test::at(position));
    }
    for (std::uint32_t corner = 0; corner < 4; ++corner) {
        for (const std::uint32_t v : {0U, 1 + corner, 1 + ((corner + 1) % 4)}) {
            mesh.m_indices.push_back(center + v);
        }
    }
    return mesh;
}

// Cada cáscara se mira sola: que haya otra delante no la hace cóncava.
TEST(ConcaveTrianglesTest, SeparateAndOverlappingCubesAreConvexShells) {
    EXPECT_EQ(concave_triangles(cube()), 0U);
    EXPECT_EQ(concave_triangles(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{5.0F, 0.0F, 0.0F}})),
              0U);
    EXPECT_EQ(concave_triangles(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{1.0F, 1.0F, 1.0F}})),
              0U);
}

// Lo que pasaría con dos paredes que comparten una esquina: el índice soldado las une en una
// sola cáscara, y esa cáscara no es convexa.
TEST(ConcaveTrianglesTest, TwoCubesTouchingAtACornerAreOneConcaveShell) {
    EXPECT_GT(concave_triangles(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 2.0F}})),
              0U);
}

// Una abolladura de 1 mm se ve; el mismo milímetro hacia afuera es una pirámide baja, convexa.
TEST(ConcaveTrianglesTest, ADentIsConcaveAndABumpIsNot) {
    EXPECT_GT(concave_triangles(dented_cube(0.001F)), 0U);
    EXPECT_EQ(concave_triangles(dented_cube(-0.001F)), 0U);
}

// --- Los modelos ---------------------------------------------------------------------------

struct box {
    vec3 m_min;
    vec3 m_max;
};

struct cooked_mesh {
    std::vector<mesh_vertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    std::vector<std::uint32_t> m_shells;
    std::vector<mesh_submesh> m_submeshes;

    // La caja de cada cáscara, en el orden de sus números.
    [[nodiscard]] std::vector<box> shell_boxes() const {
        std::vector<box> boxes;
        for (std::size_t v = 0; v < m_vertices.size(); ++v) {
            const vec3 p = m_vertices[v].m_position;
            if (m_shells[v] >= boxes.size()) {
                boxes.resize(m_shells[v] + 1,
                             {.m_min = {1e9F, 1e9F, 1e9F}, .m_max = {-1e9F, -1e9F, -1e9F}});
            }
            box &bounds = boxes[m_shells[v]];
            bounds.m_min = {std::min(bounds.m_min.m_x, p.m_x), std::min(bounds.m_min.m_y, p.m_y),
                            std::min(bounds.m_min.m_z, p.m_z)};
            bounds.m_max = {std::max(bounds.m_max.m_x, p.m_x), std::max(bounds.m_max.m_y, p.m_y),
                            std::max(bounds.m_max.m_z, p.m_z)};
        }
        return boxes;
    }
};

// Vacía si el build no cocinó el modelo.
cooked_mesh read_model(std::string_view name) {
    const std::vector<std::byte> bytes =
        mz::test::read_file(std::string{MZ_COOKED_MODELS} + "/" + std::string{name});
    const auto asset = mz::core::read_asset(bytes);
    if (!asset.has_value()) {
        return {};
    }
    return {
        .m_vertices = section_as<mesh_vertex>(asset.value(), section_kind::mesh_vertices),
        .m_indices = section_as<std::uint32_t>(asset.value(), section_kind::mesh_indices),
        .m_shells = section_as<std::uint32_t>(asset.value(), section_kind::mesh_shells),
        .m_submeshes = section_as<mesh_submesh>(asset.value(), section_kind::mesh_submeshes),
    };
}

std::size_t count_boxes(const std::vector<box> &boxes, const box &expected) {
    return static_cast<std::size_t>(std::ranges::count_if(boxes, [&expected](const box &found) {
        return nearly_equal(found.m_min, expected.m_min, tolerance) &&
               nearly_equal(found.m_max, expected.m_max, tolerance);
    }));
}

// Un poste de 2,2 m apoyado en el piso y centrado en el origen, con una placa a la altura del
// pecho. La placa está en −Z, el frente de un modelo en el engine: en Blender se modela en −Y.
TEST(TrainingPostTest, IsAPostWithAPlateOnItsFront) {
    const cooked_mesh post = read_model("training_post.mzasset");
    const std::vector<box> boxes = post.shell_boxes();

    ASSERT_EQ(boxes.size(), 2U);
    EXPECT_EQ(count_boxes(boxes, {.m_min = {-0.15F, 0.0F, -0.15F}, .m_max = {0.15F, 2.2F, 0.15F}}),
              1U);
    EXPECT_EQ(count_boxes(boxes, {.m_min = {-0.3F, 1.25F, -0.18F}, .m_max = {0.3F, 1.75F, -0.13F}}),
              1U);
}

// Madera y hierro: el corte tiene que funcionar en una malla con más de un material.
TEST(TrainingPostTest, HasTwoMaterials) {
    EXPECT_EQ(read_model("training_post.mzasset").m_submeshes.size(), 2U);
}

TEST(TrainingPostTest, EveryShellIsConvex) {
    const cooked_mesh post = read_model("training_post.mzasset");

    ASSERT_FALSE(post.m_indices.empty());
    EXPECT_EQ(concave_triangles(post.m_vertices, post.m_indices, post.m_shells), 0U);
}

// Un piso, cuatro paredes y cuatro pilares, cada uno su cáscara. Las paredes dejan adentro
// 8 × 8 m y tienen 3 m de alto; bajan 0,1 m dentro del piso, que está en y = 0.
TEST(RoomTest, HasAFloorFourWallsAndFourPillars) {
    const cooked_mesh room = read_model("room.mzasset");
    const std::vector<box> boxes = room.shell_boxes();

    ASSERT_EQ(boxes.size(), 9U);
    EXPECT_EQ(count_boxes(boxes, {.m_min = {-4.5F, -0.2F, -4.5F}, .m_max = {4.5F, 0.0F, 4.5F}}),
              1U);
    for (const float side : {-1.0F, 1.0F}) {
        // De un lado, de 4 a 4,3; del otro, de −4,3 a −4.
        const float low = (side * 4.15F) - 0.15F;
        const float high = (side * 4.15F) + 0.15F;
        EXPECT_EQ(count_boxes(boxes, {.m_min = {low, -0.1F, -4.15F}, .m_max = {high, 3.0F, 4.15F}}),
                  1U);
        EXPECT_EQ(count_boxes(boxes, {.m_min = {-4.15F, -0.1F, low}, .m_max = {4.15F, 3.0F, high}}),
                  1U);
        for (const float other : {-4.15F, 4.15F}) {
            const vec3 center{side * 4.15F, 0.0F, other};
            EXPECT_EQ(count_boxes(boxes, {.m_min = center + vec3{-0.3F, -0.1F, -0.3F},
                                          .m_max = center + vec3{0.3F, 3.2F, 0.3F}}),
                      1U);
        }
    }
}

TEST(RoomTest, EveryShellIsConvex) {
    const cooked_mesh room = read_model("room.mzasset");

    ASSERT_FALSE(room.m_indices.empty());
    EXPECT_EQ(concave_triangles(room.m_vertices, room.m_indices, room.m_shells), 0U);
}

} // namespace
