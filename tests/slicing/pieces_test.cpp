#include "mz/slicing/pieces.h"

#include "piece_surface.h"
#include "test_meshes.h"

#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/result.h"
#include "mz/core/vec.h"
#include "mz/slicing/cap.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/section.h"
#include "mz/slicing/split.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

using mz::core::mesh_vertex;
using mz::core::plane;
using mz::core::vec3;
using mz::slicing::build_pieces;
using mz::slicing::mesh_pieces;
using mz::slicing::mesh_section;
using mz::slicing::oversized_piece;
using mz::slicing::piece;
using mz::slicing::plane_side;
using mz::slicing::section_caps;
using mz::slicing::signed_distances;
using mz::slicing::split_mesh;
using mz::test::is_closed;
using mz::test::same_position;
using mz::test::slicing_memory;
using mz::test::surface_of;
using mz::test::test_mesh;
using mz::test::volume_of;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

// Todo lo que build_pieces() recibe de los pasos anteriores.
struct cut_steps {
    signed_distances m_distances;
    mesh_section m_section;
    section_caps m_caps;
    split_mesh m_split;
};

cut_steps cut(const test_mesh &mesh, const plane &by, slicing_memory &memory) {
    signed_distances distances = mz::slicing::classify_vertices(mesh.view(), by, memory.m_out);
    mesh_section section =
        mz::slicing::find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    const auto contours =
        mz::slicing::chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch);
    section_caps caps =
        mz::slicing::cap_contours(by, section, contours.value(), memory.m_out, memory.m_scratch);
    split_mesh split = mz::slicing::split_triangles(mesh.view(), distances, section, memory.m_out,
                                                    memory.m_scratch);
    return {.m_distances = std::move(distances),
            .m_section = std::move(section),
            .m_caps = std::move(caps),
            .m_split = std::move(split)};
}

mz::core::result<mesh_pieces, oversized_piece>
pieces_of(const test_mesh &mesh, const cut_steps &steps, slicing_memory &memory) {
    return build_pieces(mesh.view(), steps.m_distances, steps.m_section, steps.m_caps,
                        steps.m_split, memory.m_out, memory.m_scratch);
}

mesh_pieces slice(const test_mesh &mesh, const plane &by, slicing_memory &memory) {
    return pieces_of(mesh, cut(mesh, by, memory), memory).value();
}

void expect_closed_with_volume(const test_mesh &mesh, const mesh_pieces &pieces, std::size_t number,
                               plane_side side, float volume) {
    SCOPED_TRACE(number);
    const piece &one = pieces.m_pieces[number];
    const auto surface = surface_of(mesh, pieces, one);
    EXPECT_EQ(one.m_side, side);
    EXPECT_TRUE(is_closed(surface));
    EXPECT_NEAR(volume_of(surface), volume, 1e-5F);
}

TEST(BuildPiecesTest, APlaneThatMissesTheMeshGivesNoPieces) {
    slicing_memory memory;
    const mesh_pieces pieces = slice(mz::test::cube(), plane{up, 5.0F}, memory);

    EXPECT_TRUE(pieces.m_pieces.empty());
    EXPECT_TRUE(pieces.m_model_indices.empty());
    EXPECT_TRUE(pieces.m_vertices.empty());
    EXPECT_TRUE(pieces.m_origins.empty());
    EXPECT_TRUE(pieces.m_indices.empty());
}

// El primer triángulo del cubo empieza en una esquina de abajo: el pedazo 0 es el de abajo.
TEST(BuildPiecesTest, ACubeGivesTwo) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::cube();
    const mesh_pieces pieces = slice(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 2U);
    expect_closed_with_volume(mesh, pieces, 0, plane_side::negative, 6.0F);
    expect_closed_with_volume(mesh, pieces, 1, plane_side::positive, 2.0F);
}

// Cada mitad del cubo, contada a mano. La tapa de arriba o de abajo del cubo queda entera: 2
// triángulos. Cada cara lateral le deja 3 triángulos, sobre 2 vértices originales y 3 nuevos. Y la
// tapa del corte son 6 triángulos sobre 8 puntos.
TEST(BuildPiecesTest, EachPieceHasItsStretchOfEveryList) {
    slicing_memory memory;
    const mesh_pieces pieces = slice(mz::test::cube(), plane{up, 0.0F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 2U);
    for (std::uint32_t i = 0; i < 2; ++i) {
        const piece &half = pieces.m_pieces[i];
        EXPECT_EQ(half.m_first_model_index, i * 6);
        EXPECT_EQ(half.m_model_index_count, 6U);
        EXPECT_EQ(half.m_first_vertex, i * 28);
        EXPECT_EQ(half.m_vertex_count, 4U * 2U + 4U * 3U + 8U);
        EXPECT_EQ(half.m_first_index, i * 54);
        EXPECT_EQ(half.m_skin_index_count, 4U * 3U * 3U);
        EXPECT_EQ(half.m_cap_index_count, 6U * 3U);
    }
    EXPECT_EQ(pieces.m_model_indices.size(), 12U);
    EXPECT_EQ(pieces.m_vertices.size(), 56U);
    EXPECT_EQ(pieces.m_origins.size(), 56U);
    EXPECT_EQ(pieces.m_indices.size(), 108U);
}

// Un tetraedro con dos vértices arriba y dos abajo. A los dos de arriba los une una sola arista,
// que en los dos triángulos que la comparten va del último vértice al primero.
TEST(BuildPiecesTest, AnEdgeThatClosesItsTrianglesJoinsToo) {
    slicing_memory memory;
    test_mesh mesh{
        .m_vertices = {mz::test::at({-1.0F, 1.0F, 0.0F}), mz::test::at({1.0F, 1.0F, 0.0F}),
                       mz::test::at({0.0F, -1.0F, 1.0F}), mz::test::at({0.0F, -1.0F, -1.0F})},
        .m_indices = {0, 2, 1, 1, 3, 0, 2, 0, 3, 1, 2, 3},
        .m_weld = {},
        .m_shells = {}};
    mz::test::cook(mesh);
    const mesh_pieces pieces = slice(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 2U);
    expect_closed_with_volume(mesh, pieces, 0, plane_side::positive, 2.0F / 3.0F);
    expect_closed_with_volume(mesh, pieces, 1, plane_side::negative, 2.0F / 3.0F);
}

// Las dos patas quedan del mismo lado del plano, y nada las une: son dos pedazos.
TEST(BuildPiecesTest, AUCutThroughBothLegsGivesThree) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::letter_u();
    const mesh_pieces pieces = slice(mesh, plane{up, 1.5F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 3U);
    expect_closed_with_volume(mesh, pieces, 0, plane_side::negative, 4.0F);
    expect_closed_with_volume(mesh, pieces, 1, plane_side::positive, 1.5F);
    expect_closed_with_volume(mesh, pieces, 2, plane_side::positive, 1.5F);
}

TEST(BuildPiecesTest, TwoSeparateShellsGiveFour) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::joined(mz::test::cube(), mz::test::cube(), {5.0F, 0.0F, 0.0F});
    const mesh_pieces pieces = slice(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 4U);
    expect_closed_with_volume(mesh, pieces, 0, plane_side::negative, 6.0F);
    expect_closed_with_volume(mesh, pieces, 1, plane_side::positive, 2.0F);
    expect_closed_with_volume(mesh, pieces, 2, plane_side::negative, 6.0F);
    expect_closed_with_volume(mesh, pieces, 3, plane_side::positive, 2.0F);
}

// El plano corta el primer cubo y pasa por debajo del segundo, que queda entero: usa solo los
// vértices del modelo.
TEST(BuildPiecesTest, AShellThatIsNotCrossedIsAWholePiece) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::joined(mz::test::cube(), mz::test::cube(), {0.0F, 5.0F, 0.0F});
    const mesh_pieces pieces = slice(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 3U);
    expect_closed_with_volume(mesh, pieces, 2, plane_side::positive, 8.0F);
    const piece &whole = pieces.m_pieces[2];
    EXPECT_EQ(whole.m_model_index_count, 36U);
    EXPECT_EQ(whole.m_vertex_count, 0U);
    EXPECT_EQ(whole.m_skin_index_count, 0U);
    EXPECT_EQ(whole.m_cap_index_count, 0U);
}

// Un vértice propio es la copia exacta de uno del modelo, de uno de la piel nueva o de uno de la
// tapa de su lado, y su origen dice en qué lugar de la superficie está.
TEST(BuildPiecesTest, EachOwnVertexIsAnExactCopyOfItsOrigin) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::cube();
    const plane by{normalize(vec3{1.0F, 2.0F, -0.5F}), 0.2F};
    const cut_steps steps = cut(mesh, by, memory);
    const auto pieces = pieces_of(mesh, steps, memory);
    ASSERT_TRUE(pieces.has_value());
    ASSERT_EQ(pieces.value().m_pieces.size(), 2U);

    const auto same = [](const mesh_vertex &a, const mesh_vertex &b) {
        return same_position(a.m_position, b.m_position) && same_position(a.m_normal, b.m_normal) &&
               mz::core::exactly_equal(a.m_uv.m_x, b.m_uv.m_x) &&
               mz::core::exactly_equal(a.m_uv.m_y, b.m_uv.m_y);
    };
    const std::size_t originals = mesh.m_vertices.size();
    const std::size_t points = steps.m_section.m_points.size();
    for (const piece &half : pieces.value().m_pieces) {
        const bool positive = half.m_side == plane_side::positive;
        std::size_t from_model = 0;
        std::size_t from_split = 0;
        std::size_t from_cap = 0;
        for (std::uint32_t i = 0; i < half.m_vertex_count; ++i) {
            const mesh_vertex &vertex = pieces.value().m_vertices[half.m_first_vertex + i];
            const std::uint32_t origin = pieces.value().m_origins[half.m_first_vertex + i];
            for (std::size_t v = 0; v < originals; ++v) {
                from_model +=
                    mesh.m_weld[v] == origin && same(mesh.m_vertices[v], vertex) ? 1U : 0U;
            }
            for (const auto &fresh : steps.m_split.m_vertices) {
                from_split +=
                    originals + fresh.m_point == origin && same(fresh.m_vertex, vertex) ? 1U : 0U;
            }
            for (std::size_t p = 0; p < points; ++p) {
                const mesh_vertex &capped = steps.m_caps.m_vertices[positive ? p : points + p];
                from_cap += originals + p == origin && same(capped, vertex) ? 1U : 0U;
            }
        }
        // Cada uno viene de un solo lugar, y los vértices nuevos y los de la tapa están todos.
        EXPECT_EQ(from_model + from_split + from_cap, half.m_vertex_count);
        EXPECT_GT(from_model, 0U);
        EXPECT_EQ(from_split, steps.m_split.m_vertices.size());
        EXPECT_EQ(from_cap, points);
    }
}

// Los índices de la tapa llegan solo a vértices con la normal del corte, y los de la piel, a
// ninguno.
TEST(BuildPiecesTest, TheCapComesAfterTheSkin) {
    slicing_memory memory;
    const plane by{normalize(vec3{1.0F, 2.0F, -0.5F}), 0.2F};
    const mesh_pieces pieces = slice(mz::test::cube(), by, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 2U);
    for (const piece &half : pieces.m_pieces) {
        const vec3 outward = half.m_side == plane_side::positive ? -by.normal() : by.normal();
        ASSERT_GT(half.m_skin_index_count, 0U);
        ASSERT_GT(half.m_cap_index_count, 0U);
        for (std::uint32_t i = 0; i < half.m_skin_index_count + half.m_cap_index_count; ++i) {
            const std::uint16_t index = pieces.m_indices[half.m_first_index + i];
            ASSERT_LT(index, half.m_vertex_count);
            const vec3 normal = pieces.m_vertices[half.m_first_vertex + index].m_normal;
            EXPECT_EQ(same_position(normal, outward), i >= half.m_skin_index_count);
        }
    }
}

// Láminas de dos caras que comparten vértices: 512 abajo y `above` arriba, hasta 170, y cada par de
// uno de arriba y uno de abajo es una arista que el plano y = 0 cruza. El vértice i de arriba usa
// los de abajo de a pares, j con j ^ (3i + 1): cada i arma pares distintos, así que ninguna arista
// se repite y la malla es cerrada. Como esos números usan los 9 bits de j, los pares unen todo lo
// de abajo en un solo pedazo, enorme para una malla de pocos vértices: 512 × (above + 1) propios.
test_mesh fan_of_sheets(std::uint32_t above) {
    constexpr std::uint32_t below = 512;
    test_mesh mesh;
    for (std::uint32_t j = 0; j < below; ++j) {
        mesh.m_vertices.push_back(mz::test::at({static_cast<float>(j), -1.0F, 0.0F}));
    }
    for (std::uint32_t i = 0; i < above; ++i) {
        mesh.m_vertices.push_back(mz::test::at({static_cast<float>(i), 1.0F, 1.0F}));
        for (std::uint32_t j = 0; j < below; ++j) {
            const std::uint32_t pair = j ^ (3 * i + 1);
            // Los dos sentidos del par dan las dos caras.
            mesh.m_indices.insert(mesh.m_indices.end(), {below + i, j, pair});
        }
    }
    mz::test::cook(mesh);
    return mesh;
}

constexpr std::size_t large = std::size_t{32} << 20U;

TEST(BuildPiecesTest, APieceCanUseEvery16BitIndex) {
    slicing_memory memory{large};
    const test_mesh mesh = fan_of_sheets(127);
    const mesh_pieces pieces = slice(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(pieces.m_pieces.size(), 128U);
    const piece &below = pieces.m_pieces[1];
    ASSERT_EQ(below.m_side, plane_side::negative);
    EXPECT_EQ(below.m_vertex_count, mz::slicing::piece_max_vertices);
    EXPECT_TRUE(is_closed(surface_of(mesh, pieces, below)));
}

TEST(BuildPiecesTest, APieceWithTooManyVerticesIsAnErrorAndLeavesNothing) {
    slicing_memory memory{large};
    const test_mesh mesh = fan_of_sheets(128);
    const cut_steps steps = cut(mesh, plane{up, 0.0F}, memory);
    const std::size_t used = memory.m_out.used();

    const auto pieces = pieces_of(mesh, steps, memory);

    ASSERT_FALSE(pieces.has_value());
    EXPECT_EQ(pieces.error().m_vertices, 512U * 129U);
    EXPECT_EQ(memory.m_out.used(), used);
    EXPECT_EQ(memory.m_scratch.first().used(), 0U);
}

TEST(BuildPiecesDeathTest, TheMeshFitsIn16BitIndices) {
    slicing_memory memory{large};
    test_mesh mesh = mz::test::cube();
    const cut_steps steps = cut(mesh, plane{up, 0.0F}, memory);
    mesh.m_vertices.resize(65'537);
    EXPECT_DEATH((void)pieces_of(mesh, steps, memory), "65537 vértices");
}

} // namespace
