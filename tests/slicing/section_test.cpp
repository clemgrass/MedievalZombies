#include "mz/slicing/section.h"

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace {

using mz::core::plane;
using mz::core::vec3;
using mz::slicing::classify_vertices;
using mz::slicing::cut_point;
using mz::slicing::cut_segment;
using mz::slicing::find_section;
using mz::slicing::mesh_section;
using mz::slicing::signed_distances;
using mz::test::same_position;
using mz::test::slicing_memory;
using mz::test::test_mesh;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

mesh_section section_of(const test_mesh &mesh, const plane &cut, slicing_memory &memory) {
    const signed_distances distances = classify_vertices(mesh.view(), cut, memory.m_out);
    return find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
}

TEST(FindSectionTest, ATriangleOnOneSideHasNoSegment) {
    slicing_memory memory;
    const test_mesh mesh =
        mz::test::triangle({0.0F, 1.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});
    EXPECT_TRUE(section_of(mesh, plane{up, -2.0F}, memory).m_segments.empty());
    EXPECT_TRUE(section_of(mesh, plane{up, 2.0F}, memory).m_segments.empty());
}

// Un triángulo que mira hacia +Z, con la punta arriba, cortado en y = 0.5:
//
//        0            la arista 0→1 baja y cruza en x = −0.25: ahí empieza el segmento
//      ─/─\─  y=0.5   la arista 2→0 sube y cruza en x = +0.25: ahí termina
//      1───2
TEST(FindSectionTest, OneVertexOnThePositiveSide) {
    slicing_memory memory;
    const test_mesh mesh =
        mz::test::triangle({0.0F, 1.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});

    const mesh_section section = section_of(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(section.m_segments.size(), 1U);
    ASSERT_EQ(section.m_points.size(), 2U);
    EXPECT_EQ(section.m_segments[0].m_triangle, 0U);
    const cut_point &from = section.m_points[section.m_segments[0].m_from];
    EXPECT_EQ(from.m_low, 0U);
    EXPECT_EQ(from.m_high, 1U);
    EXPECT_FLOAT_EQ(from.m_t, 0.25F);
    EXPECT_TRUE(same_position(from.m_position, {-0.25F, 0.5F, 0.0F}));
    const cut_point &to = section.m_points[section.m_segments[0].m_to];
    EXPECT_EQ(to.m_low, 0U);
    EXPECT_EQ(to.m_high, 2U);
    EXPECT_FLOAT_EQ(to.m_t, 0.25F);
    EXPECT_TRUE(same_position(to.m_position, {0.25F, 0.5F, 0.0F}));
}

// El mismo caso al revés, con dos vértices del lado positivo. Mira hacia el mismo lado, así que
// su segmento también va de −X a +X.
TEST(FindSectionTest, TwoVerticesOnThePositiveSide) {
    slicing_memory memory;
    const test_mesh mesh =
        mz::test::triangle({0.0F, -1.0F, 0.0F}, {1.0F, 1.0F, 0.0F}, {-1.0F, 1.0F, 0.0F});

    const mesh_section section = section_of(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(section.m_segments.size(), 1U);
    ASSERT_EQ(section.m_points.size(), 2U);
    const cut_point &from = section.m_points[section.m_segments[0].m_from];
    EXPECT_EQ(from.m_low, 0U);
    EXPECT_EQ(from.m_high, 2U);
    EXPECT_FLOAT_EQ(from.m_t, 0.75F);
    EXPECT_TRUE(same_position(from.m_position, {-0.75F, 0.5F, 0.0F}));
    const cut_point &to = section.m_points[section.m_segments[0].m_to];
    EXPECT_EQ(to.m_high, 1U);
    EXPECT_TRUE(same_position(to.m_position, {0.75F, 0.5F, 0.0F}));
}

// El vértice solo de su lado puede ser cualquiera de los tres: girar los índices no cambia el
// segmento.
TEST(FindSectionTest, TheLoneVertexCanBeAnyCorner) {
    for (const std::vector<std::uint32_t> &indices :
         {std::vector<std::uint32_t>{0, 1, 2}, {1, 2, 0}, {2, 0, 1}}) {
        slicing_memory memory;
        test_mesh mesh =
            mz::test::triangle({0.0F, 1.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});
        mesh.m_indices = indices;

        const mesh_section section = section_of(mesh, plane{up, 0.0F}, memory);

        ASSERT_EQ(section.m_segments.size(), 1U);
        EXPECT_TRUE(same_position(section.m_points[section.m_segments[0].m_from].m_position,
                                  {-0.5F, 0.0F, 0.0F}));
        EXPECT_TRUE(same_position(section.m_points[section.m_segments[0].m_to].m_position,
                                  {0.5F, 0.0F, 0.0F}));
    }
}

// Un vértice justo en el plano cuenta como positivo. Si los otros dos son positivos, no pasa
// nada; si son negativos, el triángulo se cruza, y los dos puntos caen exactamente sobre él.
TEST(FindSectionTest, AVertexExactlyOnThePlane) {
    slicing_memory memory;
    const test_mesh above =
        mz::test::triangle({0.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 0.0F}, {-1.0F, 1.0F, 0.0F});
    EXPECT_TRUE(section_of(above, plane{up, 0.0F}, memory).m_segments.empty());

    const test_mesh below =
        mz::test::triangle({0.0F, 0.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});
    const mesh_section section = section_of(below, plane{up, 0.0F}, memory);
    ASSERT_EQ(section.m_segments.size(), 1U);
    ASSERT_EQ(section.m_points.size(), 2U);
    EXPECT_TRUE(same_position(section.m_points[0].m_position, {}));
    EXPECT_TRUE(same_position(section.m_points[1].m_position, {}));
}

// Un plano que contiene la arista 0–1. Con el triángulo hacia arriba no hay cruce; hacia abajo,
// los puntos caen sobre los dos extremos de la arista.
TEST(FindSectionTest, AnEdgeExactlyOnThePlane) {
    slicing_memory memory;
    const vec3 left{-1.0F, 0.0F, 0.0F};
    const vec3 right{1.0F, 0.0F, 0.0F};
    const test_mesh above = mz::test::triangle(left, right, {0.0F, 1.0F, 0.0F});
    EXPECT_TRUE(section_of(above, plane{up, 0.0F}, memory).m_segments.empty());

    const test_mesh below = mz::test::triangle(right, left, {0.0F, -1.0F, 0.0F});
    const mesh_section section = section_of(below, plane{up, 0.0F}, memory);
    ASSERT_EQ(section.m_segments.size(), 1U);
    EXPECT_TRUE(same_position(section.m_points[section.m_segments[0].m_from].m_position, left));
    EXPECT_TRUE(same_position(section.m_points[section.m_segments[0].m_to].m_position, right));
}

// Dos triángulos que miran hacia +Z y comparten la arista vertical del medio, que es una
// costura: sus vértices están dos veces (0 y 3 arriba, 1 y 4 abajo).
//
//      2──0,3        El plano cruza tres aristas soldadas, no cuatro. El segmento de la
//      │ / │ \       izquierda termina en el punto del medio, y ahí mismo empieza el otro.
//      ·  1,4──5
TEST(FindSectionTest, NeighborsAcrossASeamShareTheirPoint) {
    slicing_memory memory;
    test_mesh mesh =
        mz::test::triangle({0.0F, 1.0F, 0.0F}, {-2.0F, 1.0F, 0.0F}, {0.0F, -1.0F, 0.0F});
    mesh.m_vertices.push_back(mz::test::at({0.0F, 1.0F, 0.0F}));
    mesh.m_vertices.push_back(mz::test::at({0.0F, -1.0F, 0.0F}));
    mesh.m_vertices.push_back(mz::test::at({2.0F, -1.0F, 0.0F}));
    mesh.m_indices.insert(mesh.m_indices.end(), {3, 4, 5});
    mz::test::cook(mesh);

    const mesh_section section = section_of(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(section.m_segments.size(), 2U);
    EXPECT_EQ(section.m_points.size(), 3U);
    const cut_segment &left = section.m_segments[0];
    const cut_segment &right = section.m_segments[1];
    EXPECT_EQ(left.m_to, right.m_from);
    EXPECT_NE(left.m_from, right.m_to);
    EXPECT_EQ(right.m_triangle, 1U);
    EXPECT_TRUE(same_position(section.m_points[left.m_to].m_position, {}));
}

// El cubo cortado al medio: 8 triángulos cruzados (2 por cada cara de los lados), y un punto en
// cada arista vertical y en cada diagonal. Es una malla cerrada: cada punto empieza un segmento
// y termina otro.
TEST(FindSectionTest, InAClosedMeshEachPointStartsOneSegmentAndEndsAnother) {
    slicing_memory memory;
    const mesh_section section = section_of(mz::test::cube(), plane{up, 0.0F}, memory);

    ASSERT_EQ(section.m_segments.size(), 8U);
    ASSERT_EQ(section.m_points.size(), 8U);
    std::vector<int> starts(8, 0);
    std::vector<int> ends(8, 0);
    for (const cut_segment &segment : section.m_segments) {
        ++starts[segment.m_from];
        ++ends[segment.m_to];
    }
    EXPECT_EQ(starts, std::vector<int>(8, 1));
    EXPECT_EQ(ends, std::vector<int>(8, 1));
}

// Visto desde +Y, el contorno del cubo gira en sentido antihorario: el producto cruz de cada
// segmento con el centro a su izquierda apunta hacia la normal del plano.
TEST(FindSectionTest, AnOuterContourTurnsCounterclockwiseSeenFromThePositiveSide) {
    slicing_memory memory;
    const mesh_section section = section_of(mz::test::cube(), plane{up, 0.0F}, memory);

    ASSERT_FALSE(section.m_segments.empty());
    for (const cut_segment &segment : section.m_segments) {
        const vec3 from = section.m_points[segment.m_from].m_position;
        const vec3 to = section.m_points[segment.m_to].m_position;
        EXPECT_GT(dot(cross(from, to), up), 0.0F);
    }
}

// Los números salen en el orden de los triángulos: la misma malla da siempre los mismos.
TEST(FindSectionTest, PointsAreNumberedInTriangleOrder) {
    slicing_memory memory;
    const mesh_section section = section_of(mz::test::cube(), plane{up, 0.0F}, memory);

    ASSERT_FALSE(section.m_segments.empty());
    std::uint32_t next = 0;
    for (const cut_segment &segment : section.m_segments) {
        EXPECT_LE(segment.m_from, next);
        next = std::max(next, segment.m_from + 1);
        EXPECT_LE(segment.m_to, next);
        next = std::max(next, segment.m_to + 1);
    }
    EXPECT_TRUE(std::ranges::is_sorted(section.m_segments, {}, &cut_segment::m_triangle));
}

TEST(FindSectionTest, GivesBackItsScratchMemory) {
    slicing_memory memory;
    (void)section_of(mz::test::cube(), plane{up, 0.0F}, memory);
    EXPECT_GT(memory.m_scratch.first().peak(), 0U);
    EXPECT_EQ(memory.m_scratch.first().used(), 0U);
}

TEST(FindSectionDeathTest, TheDistancesAreOfTheSameMesh) {
    slicing_memory memory;
    const signed_distances distances = classify_vertices(
        mz::test::triangle({}, {1.0F, 0.0F, 0.0F}, up).view(), plane{up, 0.0F}, memory.m_out);
    const test_mesh other = mz::test::cube();
    EXPECT_DEATH((void)find_section(other.view(), distances, memory.m_out, memory.m_scratch),
                 "3 distancias.*24 vértices");
}

TEST(FindSectionDeathTest, TheIndicesComeInTriangles) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    mesh.m_indices.pop_back();
    EXPECT_DEATH((void)section_of(mesh, plane{up, 0.0F}, memory), "35 índices");
}

} // namespace
