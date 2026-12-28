#include "mz/slicing/classify.h"

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/core/vec.h"

#include <gtest/gtest.h>

#include <vector>

namespace {

using mz::core::plane;
using mz::core::vec3;
using mz::slicing::classify_vertices;
using mz::slicing::plane_side;
using mz::slicing::side_of;
using mz::slicing::signed_distances;
using mz::test::slicing_memory;
using mz::test::test_mesh;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

std::vector<float> values_of(const signed_distances &distances) {
    return {distances.m_values.begin(), distances.m_values.end()};
}

TEST(SideOfTest, TheSignOfTheDistanceDecides) {
    EXPECT_EQ(side_of(0.5F), plane_side::positive);
    EXPECT_EQ(side_of(-0.5F), plane_side::negative);
}

// El desempate: justo en el plano cuenta como positivo, también con el cero negativo, que sale
// de algunas restas y productos.
TEST(SideOfTest, ExactlyZeroCountsAsPositive) {
    EXPECT_EQ(side_of(0.0F), plane_side::positive);
    EXPECT_EQ(side_of(-0.0F), plane_side::positive);
}

TEST(ClassifyVerticesTest, MeasuresEachVertexFromThePlane) {
    slicing_memory memory;
    const test_mesh mesh =
        mz::test::triangle({0.0F, 3.0F, 0.0F}, {5.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 7.0F});

    const signed_distances distances =
        classify_vertices(mesh.view(), plane{up, 1.0F}, memory.m_out);

    EXPECT_EQ(values_of(distances), (std::vector{2.0F, -1.0F, 0.0F}));
}

// Las copias de un vértice no se miden: toman la distancia del vértice soldado. Aquí la copia
// tiene otra posición a propósito, para ver de dónde salió el número.
TEST(ClassifyVerticesTest, ACopyTakesTheDistanceOfItsWeldedVertex) {
    slicing_memory memory;
    test_mesh mesh = mz::test::triangle({0.0F, 3.0F, 0.0F}, {5.0F, 0.0F, 0.0F}, {0.0F, 9.0F, 0.0F});
    mesh.m_weld = {0, 1, 0};

    const signed_distances distances =
        classify_vertices(mesh.view(), plane{up, 0.0F}, memory.m_out);

    EXPECT_EQ(values_of(distances), (std::vector{3.0F, 0.0F, 3.0F}));
}

TEST(ClassifyVerticesDeathTest, TheWeldNeedsOneEntryPerVertex) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    mesh.m_weld.pop_back();
    EXPECT_DEATH((void)classify_vertices(mesh.view(), plane{up, 0.0F}, memory.m_out),
                 "23 entradas.*24 vértices");
}

// El índice soldado apunta siempre al primero de los repetidos: uno que apunta hacia adelante
// leería una distancia que todavía no se midió.
TEST(ClassifyVerticesDeathTest, TheWeldNeverPointsForward) {
    slicing_memory memory;
    test_mesh mesh = mz::test::triangle({}, {1.0F, 0.0F, 0.0F}, up);
    mesh.m_weld = {1, 1, 2};
    EXPECT_DEATH((void)classify_vertices(mesh.view(), plane{up, 0.0F}, memory.m_out),
                 "vértice 0.*apunta al 1");
}

} // namespace
