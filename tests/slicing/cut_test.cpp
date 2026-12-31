#include "mz/slicing/cut.h"

#include "piece_surface.h"
#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/pieces.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <variant>

namespace {

using mz::core::plane;
using mz::core::vec3;
using mz::slicing::cut_mesh;
using mz::slicing::open_contour;
using mz::slicing::oversized_piece;
using mz::slicing::piece;
using mz::slicing::plane_side;
using mz::test::is_closed;
using mz::test::slicing_memory;
using mz::test::surface_of;
using mz::test::test_mesh;
using mz::test::volume_of;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

// Los seis pasos seguidos: el cubo de 2 m, cortado a 0,5 m sobre su centro.
TEST(CutMeshTest, ACubeGivesTwoClosedPieces) {
    slicing_memory memory;
    const test_mesh mesh = mz::test::cube();
    const auto cut = cut_mesh(mesh.view(), plane{up, 0.5F}, memory.m_out, memory.m_scratch);

    ASSERT_TRUE(cut.has_value());
    ASSERT_EQ(cut.value().m_pieces.size(), 2U);
    const piece &below = cut.value().m_pieces[0];
    const piece &above = cut.value().m_pieces[1];
    EXPECT_EQ(below.m_side, plane_side::negative);
    EXPECT_EQ(above.m_side, plane_side::positive);
    EXPECT_TRUE(is_closed(surface_of(mesh, cut.value(), below)));
    EXPECT_TRUE(is_closed(surface_of(mesh, cut.value(), above)));
    EXPECT_NEAR(volume_of(surface_of(mesh, cut.value(), below)), 6.0F, 1e-5F);
    EXPECT_NEAR(volume_of(surface_of(mesh, cut.value(), above)), 2.0F, 1e-5F);
}

TEST(CutMeshTest, APlaneThatMissesTheMeshGivesNoPieces) {
    slicing_memory memory;
    const auto cut =
        cut_mesh(mz::test::cube().view(), plane{up, 5.0F}, memory.m_out, memory.m_scratch);

    ASSERT_TRUE(cut.has_value());
    EXPECT_TRUE(cut.value().m_pieces.empty());
}

// Lo que ocupan los pasos de en medio se devuelve: en la salida quedan solo los pedazos, y por eso
// varios cortes de un mismo paso caben en su arena.
TEST(CutMeshTest, OnlyThePiecesStayInTheOutput) {
    slicing_memory memory;
    const auto cut =
        cut_mesh(mz::test::cube().view(), plane{up, 0.0F}, memory.m_out, memory.m_scratch);

    ASSERT_TRUE(cut.has_value());
    const auto &pieces = cut.value();
    const std::size_t written =
        pieces.m_pieces.span().size_bytes() + pieces.m_model_indices.span().size_bytes() +
        pieces.m_vertices.span().size_bytes() + pieces.m_origins.span().size_bytes() +
        pieces.m_indices.span().size_bytes();
    // El relleno de alineación entre las cinco listas.
    EXPECT_LE(memory.m_out.used(), written + 64);
    EXPECT_EQ(memory.m_scratch.first().used(), 0U);
    EXPECT_EQ(memory.m_scratch.second().used(), 0U);
}

// Al cubo le falta el último triángulo, que el plano cruza.
TEST(CutMeshTest, AnOpenMeshIsAnErrorAndLeavesNothing) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    mesh.m_indices.resize(mesh.m_indices.size() - 3);
    mz::test::cook(mesh);
    const auto cut = cut_mesh(mesh.view(), plane{up, 0.0F}, memory.m_out, memory.m_scratch);

    ASSERT_FALSE(cut.has_value());
    EXPECT_TRUE(std::holds_alternative<open_contour>(cut.error()));
    EXPECT_EQ(memory.m_out.used(), 0U);
}

TEST(CutMeshTest, APieceThatDoesNotFitIsAnErrorAndLeavesNothing) {
    slicing_memory memory{std::size_t{32} << 20U};
    const auto cut = cut_mesh(mz::test::fan_of_sheets(128).view(), plane{up, 0.0F}, memory.m_out,
                              memory.m_scratch);

    ASSERT_FALSE(cut.has_value());
    EXPECT_TRUE(std::holds_alternative<oversized_piece>(cut.error()));
    EXPECT_EQ(memory.m_out.used(), 0U);
}

} // namespace
