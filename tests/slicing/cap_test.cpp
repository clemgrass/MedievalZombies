#include "mz/slicing/cap.h"

#include "test_meshes.h"

#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/scalar.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/section.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace {

using mz::core::exactly_equal;
using mz::core::mesh_vertex;
using mz::core::plane;
using mz::core::vec3;
using mz::slicing::cap_contours;
using mz::slicing::cap_triangle;
using mz::slicing::make_plane_basis;
using mz::slicing::mesh_section;
using mz::slicing::plane_basis;
using mz::slicing::plane_side;
using mz::slicing::section_caps;
using mz::slicing::section_contours;
using mz::test::same_position;
using mz::test::slicing_memory;
using mz::test::test_mesh;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

struct capped {
    mesh_section m_section;
    section_contours m_contours;
    section_caps m_caps;
};

capped cap(const test_mesh &mesh, const plane &cut, slicing_memory &memory) {
    const auto distances = mz::slicing::classify_vertices(mesh.view(), cut, memory.m_out);
    mesh_section section =
        mz::slicing::find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    section_contours contours =
        mz::slicing::chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch).value();
    section_caps caps = cap_contours(cut, section, contours, memory.m_out, memory.m_scratch);
    return {.m_section = std::move(section),
            .m_contours = std::move(contours),
            .m_caps = std::move(caps)};
}

// La suma de las áreas de los triángulos de un lado, como vector: apunta hacia donde miran.
vec3 area_of(const section_caps &caps, plane_side side) {
    vec3 total;
    for (const cap_triangle &triangle : caps.m_triangles) {
        if (triangle.m_side == side) {
            const vec3 a = caps.m_vertices[triangle.m_indices[0]].m_position;
            const vec3 b = caps.m_vertices[triangle.m_indices[1]].m_position;
            const vec3 c = caps.m_vertices[triangle.m_indices[2]].m_position;
            total = total + cross(b - a, c - a) * 0.5F;
        }
    }
    return total;
}

void expect_basis_of(vec3 normal) {
    const plane_basis basis = make_plane_basis(normal);
    EXPECT_NEAR(length(basis.m_u), 1.0F, 1e-6F);
    EXPECT_NEAR(length(basis.m_v), 1.0F, 1e-6F);
    EXPECT_NEAR(dot(basis.m_u, basis.m_v), 0.0F, 1e-6F);
    EXPECT_TRUE(nearly_equal(cross(basis.m_u, basis.m_v), normal, 1e-6F));
}

TEST(PlaneBasisTest, IsRightHandedForAnyNormal) {
    for (const float sign : {1.0F, -1.0F}) {
        // La componente más chica es la x, la y y la z.
        expect_basis_of(normalize(vec3{0.1F, 0.7F, -0.5F}) * sign);
        expect_basis_of(normalize(vec3{0.7F, 0.1F, 0.5F}) * sign);
        expect_basis_of(normalize(vec3{-0.5F, 0.7F, 0.1F}) * sign);
        // Sobre los ejes, con empates.
        expect_basis_of(vec3{1.0F, 0.0F, 0.0F} * sign);
        expect_basis_of(vec3{0.0F, 1.0F, 0.0F} * sign);
        expect_basis_of(vec3{0.0F, 0.0F, 1.0F} * sign);
        expect_basis_of(normalize(vec3{1.0F, 1.0F, 1.0F}) * sign);
    }
}

TEST(CapContoursTest, APlaneThatMissesTheMeshHasNoCaps) {
    slicing_memory memory;
    const capped result = cap(mz::test::cube(), plane{up, 5.0F}, memory);

    EXPECT_TRUE(result.m_caps.m_vertices.empty());
    EXPECT_TRUE(result.m_caps.m_triangles.empty());
    EXPECT_EQ(result.m_caps.m_forced_ears, 0U);
}

// El cubo de 2 m al medio: un cuadrado de 4 m² con 8 puntos, así que 6 triángulos por lado.
TEST(CapContoursTest, ACubeCutInHalfGetsOneCapPerSide) {
    slicing_memory memory;
    const capped result = cap(mz::test::cube(), plane{up, 0.0F}, memory);

    ASSERT_EQ(result.m_section.m_points.size(), 8U);
    EXPECT_EQ(result.m_caps.m_vertices.size(), 16U);
    ASSERT_EQ(result.m_caps.m_triangles.size(), 12U);
    EXPECT_EQ(result.m_caps.m_forced_ears, 0U);
    // Hacia afuera: la mitad de arriba (la positiva) se tapa por abajo.
    EXPECT_TRUE(nearly_equal(area_of(result.m_caps, plane_side::positive), up * -4.0F, 1e-6F));
    EXPECT_TRUE(nearly_equal(area_of(result.m_caps, plane_side::negative), up * 4.0F, 1e-6F));
}

// Con un plano inclinado, para que cada componente cuente.
TEST(CapContoursTest, EachPointHasAVertexOnEachSide) {
    slicing_memory memory;
    const plane cut{normalize(vec3{1.0F, 2.0F, -0.5F}), 0.2F};
    const capped result = cap(mz::test::cube(), cut, memory);
    const plane_basis basis = make_plane_basis(cut.normal());

    const std::size_t points = result.m_section.m_points.size();
    ASSERT_GT(points, 0U);
    ASSERT_EQ(result.m_caps.m_vertices.size(), 2 * points);
    for (std::size_t p = 0; p < points; ++p) {
        const vec3 position = result.m_section.m_points[p].m_position;
        const mesh_vertex &positive = result.m_caps.m_vertices[p];
        const mesh_vertex &negative = result.m_caps.m_vertices[points + p];
        // Bit a bit en el lugar del punto, que es el de la piel.
        EXPECT_TRUE(same_position(positive.m_position, position));
        EXPECT_TRUE(same_position(negative.m_position, position));
        EXPECT_TRUE(same_position(positive.m_normal, -cut.normal()));
        EXPECT_TRUE(same_position(negative.m_normal, cut.normal()));
        // La proyección, en metros, y la misma en las dos tapas.
        EXPECT_TRUE(exactly_equal(positive.m_uv.m_x, dot(position, basis.m_u)));
        EXPECT_TRUE(exactly_equal(positive.m_uv.m_y, dot(position, basis.m_v)));
        EXPECT_TRUE(exactly_equal(negative.m_uv.m_x, positive.m_uv.m_x));
        EXPECT_TRUE(exactly_equal(negative.m_uv.m_y, positive.m_uv.m_y));
    }
}

TEST(CapContoursTest, TheTrianglesComeInPairsWithOppositeTurns) {
    slicing_memory memory;
    const capped result = cap(mz::test::cube(), plane{up, 0.0F}, memory);
    const auto points = static_cast<std::uint32_t>(result.m_section.m_points.size());
    const auto &triangles = result.m_caps.m_triangles;

    ASSERT_FALSE(triangles.empty());
    ASSERT_EQ(triangles.size() % 2, 0U);
    for (std::size_t i = 0; i < triangles.size(); i += 2) {
        const auto [a, b, c] = triangles[i].m_indices;
        const auto [d, e, f] = triangles[i + 1].m_indices;
        EXPECT_EQ(triangles[i].m_side, plane_side::positive);
        EXPECT_EQ(triangles[i + 1].m_side, plane_side::negative);
        EXPECT_EQ(d, points + a);
        EXPECT_EQ(e, points + c);
        EXPECT_EQ(f, points + b);
    }
}

// Dos cubos separados: dos contornos, cada uno con su tapa.
TEST(CapContoursTest, EachContourGetsItsOwnTriangles) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::joined(mz::test::cube(), mz::test::cube(), {5.0F, 0.0F, 0.0F});
    const capped result = cap(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(result.m_contours.m_contours.size(), 2U);
    ASSERT_EQ(result.m_caps.m_triangles.size(), 24U);
    for (std::size_t i = 0; i < 24; ++i) {
        const cap_triangle &triangle = result.m_caps.m_triangles[i];
        const std::uint32_t contour = i < 12 ? 0 : 1;
        EXPECT_EQ(triangle.m_contour, contour);
        for (const std::uint32_t index : triangle.m_indices) {
            // El segundo cubo está en x de 4 a 6.
            EXPECT_EQ(result.m_caps.m_vertices[index].m_position.m_x > 2.0F, contour == 1);
        }
    }
    EXPECT_TRUE(nearly_equal(area_of(result.m_caps, plane_side::negative), up * 8.0F, 1e-6F));
}

// Un cubo dado vuelta: sus triángulos miran hacia adentro y el contorno gira al revés. La tapa lo
// sigue, para que el pedazo quede cerrado, pero la normal con que se ilumina no cambia.
TEST(CapContoursTest, AnInvertedContourKeepsItsOwnTurn) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    for (std::size_t i = 0; i < mesh.m_indices.size(); i += 3) {
        std::swap(mesh.m_indices[i + 1], mesh.m_indices[i + 2]);
    }
    const capped result = cap(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(result.m_caps.m_triangles.size(), 12U);
    EXPECT_EQ(result.m_caps.m_forced_ears, 0U);
    EXPECT_TRUE(nearly_equal(area_of(result.m_caps, plane_side::positive), up * 4.0F, 1e-6F));
    EXPECT_TRUE(nearly_equal(area_of(result.m_caps, plane_side::negative), up * -4.0F, 1e-6F));
    EXPECT_TRUE(same_position(result.m_caps.m_vertices[0].m_normal, -up));
}

// Un triángulo de dos caras, pegado a una esquina del cubo: es cerrado, y cortarlo da un contorno
// que va y vuelve entre 2 puntos. No necesita tapa: sus dos aristas ya se cierran entre sí.
TEST(CapContoursTest, AContourOfTwoPointsNeedsNoCap) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
    for (const vec3 position :
         {vec3{1.0F, 1.0F, 1.0F}, vec3{3.0F, 1.0F, 1.0F}, vec3{1.0F, 3.0F, 1.0F}}) {
        mesh.m_vertices.push_back(mz::test::at(position));
    }
    for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 1U}) {
        mesh.m_indices.push_back(first + corner);
    }
    mz::test::cook(mesh);

    // Por encima del cubo: solo corta la lámina.
    const capped above = cap(mesh, plane{up, 2.0F}, memory);
    ASSERT_EQ(above.m_contours.m_contours.size(), 1U);
    ASSERT_EQ(above.m_contours.m_contours[0].m_count, 2U);
    EXPECT_TRUE(above.m_caps.m_triangles.empty());
    EXPECT_EQ(above.m_caps.m_forced_ears, 0U);
}

// El plano toca una sola esquina del cubo, y todos los puntos caen en ella. La tapa no tiene área,
// pero está: sin ella, el pedazo quedaría abierto.
TEST(CapContoursTest, AContourWithoutAreaIsCappedToo) {
    slicing_memory memory;
    const vec3 corner{1.0F, 1.0F, 1.0F};
    const capped result =
        cap(mz::test::cube(), plane::through_point(normalize(corner), corner), memory);

    ASSERT_EQ(result.m_contours.m_contours.size(), 1U);
    const std::size_t points = result.m_section.m_points.size();
    ASSERT_GT(points, 3U);
    EXPECT_EQ(result.m_caps.m_triangles.size(), 2 * (points - 2));
    EXPECT_EQ(result.m_caps.m_forced_ears, points - 3);
    EXPECT_TRUE(same_position(area_of(result.m_caps, plane_side::positive), vec3{}));
}

// Varios contornos suman sus orejas forzadas.
TEST(CapContoursTest, TheForcedEarsOfEveryContourAddUp) {
    slicing_memory memory;
    // El plano toca una arista paralela a z: todo el contorno está sobre una línea.
    const plane cut = plane::through_point(vec3{0.6F, 0.8F, 0.0F}, vec3{1.0F, 1.0F, 0.0F});
    const std::uint32_t one = cap(mz::test::cube(), cut, memory).m_caps.m_forced_ears;
    ASSERT_GT(one, 0U);

    // El segundo cubo está corrido en z, que no cambia su distancia al plano ni en un bit: lo
    // toca igual que el primero.
    const test_mesh two = mz::test::joined(mz::test::cube(), mz::test::cube(), {0.0F, 0.0F, 5.0F});
    EXPECT_EQ(cap(two, cut, memory).m_caps.m_forced_ears, 2 * one);
}

} // namespace
