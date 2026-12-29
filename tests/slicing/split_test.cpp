#include "mz/slicing/split.h"

#include "test_meshes.h"

#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/section.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>

namespace {

using mz::core::mesh_vertex;
using mz::core::plane;
using mz::core::vec3;
using mz::slicing::classify_vertices;
using mz::slicing::find_section;
using mz::slicing::mesh_section;
using mz::slicing::plane_side;
using mz::slicing::signed_distances;
using mz::slicing::split_mesh;
using mz::slicing::split_triangle;
using mz::slicing::split_triangles;
using mz::test::same_position;
using mz::test::slicing_memory;
using mz::test::test_mesh;

using corners = std::array<std::uint32_t, 3>;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

split_mesh split(const test_mesh &mesh, const plane &cut, slicing_memory &memory) {
    const signed_distances distances = classify_vertices(mesh.view(), cut, memory.m_out);
    const mesh_section section =
        find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    return split_triangles(mesh.view(), distances, section, memory.m_out, memory.m_scratch);
}

// Mira hacia +Z, con el vértice 0 arriba.
test_mesh pointing_up() {
    return mz::test::triangle({0.0F, 1.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});
}

// Dos triángulos que comparten la arista vertical 0–2. Miran hacia +Z.
//
//      3 ─ 0
//      │ ╱ │ ╲
//      ·   2 ─ 1
test_mesh two_neighbors() {
    test_mesh mesh =
        mz::test::triangle({0.0F, 1.0F, 0.0F}, {2.0F, -1.0F, 0.0F}, {0.0F, -1.0F, 0.0F});
    // El primero queda horario con ese orden: se escribe 0, 2, 1.
    mesh.m_vertices.push_back(mz::test::at({-2.0F, 1.0F, 0.0F}));
    mesh.m_indices = {0, 2, 1, 0, 3, 2};
    mz::test::cook(mesh);
    return mesh;
}

TEST(SplitTrianglesTest, ATriangleOnOneSideIsNotInTheResult) {
    slicing_memory memory;
    const split_mesh result = split(pointing_up(), plane{up, 5.0F}, memory);
    EXPECT_TRUE(result.m_triangles.empty());
    EXPECT_TRUE(result.m_vertices.empty());
}

// Los vértices nuevos son el 3 (en la arista 0–1) y el 4 (en la 2–0).
TEST(SplitTrianglesTest, ALonePositiveVertexGivesOneTriangleAboveAndTwoBelow) {
    slicing_memory memory;
    const split_mesh result = split(pointing_up(), plane{up, 0.5F}, memory);

    ASSERT_EQ(result.m_triangles.size(), 3U);
    ASSERT_EQ(result.m_vertices.size(), 2U);
    EXPECT_EQ(result.m_triangles[0].m_indices, (corners{0, 3, 4}));
    EXPECT_EQ(result.m_triangles[0].m_side, plane_side::positive);
    EXPECT_EQ(result.m_triangles[1].m_indices, (corners{3, 1, 2}));
    EXPECT_EQ(result.m_triangles[1].m_side, plane_side::negative);
    EXPECT_EQ(result.m_triangles[2].m_indices, (corners{3, 2, 4}));
    EXPECT_EQ(result.m_triangles[2].m_side, plane_side::negative);
    EXPECT_TRUE(same_position(result.m_vertices[0].m_vertex.m_position, {-0.25F, 0.5F, 0.0F}));
    EXPECT_TRUE(same_position(result.m_vertices[1].m_vertex.m_position, {0.25F, 0.5F, 0.0F}));
}

TEST(SplitTrianglesTest, ALoneNegativeVertexGivesOneTriangleBelowAndTwoAbove) {
    slicing_memory memory;
    const test_mesh mesh =
        mz::test::triangle({0.0F, -1.0F, 0.0F}, {1.0F, 1.0F, 0.0F}, {-1.0F, 1.0F, 0.0F});
    const split_mesh result = split(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(result.m_triangles.size(), 3U);
    ASSERT_EQ(result.m_vertices.size(), 2U);
    EXPECT_EQ(result.m_triangles[0].m_indices, (corners{0, 3, 4}));
    EXPECT_EQ(result.m_triangles[0].m_side, plane_side::negative);
    EXPECT_EQ(result.m_triangles[1].m_indices, (corners{3, 1, 2}));
    EXPECT_EQ(result.m_triangles[1].m_side, plane_side::positive);
    EXPECT_EQ(result.m_triangles[2].m_indices, (corners{3, 2, 4}));
    EXPECT_EQ(result.m_triangles[2].m_side, plane_side::positive);
    EXPECT_TRUE(same_position(result.m_vertices[0].m_vertex.m_position, {0.75F, 0.5F, 0.0F}));
    EXPECT_TRUE(same_position(result.m_vertices[1].m_vertex.m_position, {-0.75F, 0.5F, 0.0F}));
}

// Con el vértice 0 en el plano y los otros debajo, los dos puntos caen sobre él: su triángulo
// queda con área 0, pero con tres índices distintos, y los otros dos cubren el original.
TEST(SplitTrianglesTest, AVertexExactlyOnThePlaneLeavesAZeroAreaTriangle) {
    slicing_memory memory;
    const split_mesh result = split(pointing_up(), plane{up, 1.0F}, memory);

    ASSERT_EQ(result.m_triangles.size(), 3U);
    ASSERT_EQ(result.m_vertices.size(), 2U);
    EXPECT_EQ(result.m_triangles[0].m_indices, (corners{0, 3, 4}));
    EXPECT_TRUE(same_position(result.m_vertices[0].m_vertex.m_position, up));
    EXPECT_TRUE(same_position(result.m_vertices[1].m_vertex.m_position, up));
}

TEST(SplitTrianglesTest, EachTriangleKnowsWhereItCameFrom) {
    slicing_memory memory;
    test_mesh mesh = pointing_up();
    // Un triángulo entero antes del que se parte.
    for (const vec3 corner :
         {vec3{0.0F, 9.0F, 0.0F}, vec3{-1.0F, 8.0F, 0.0F}, vec3{1.0F, 8.0F, 0.0F}}) {
        mesh.m_vertices.push_back(mz::test::at(corner));
    }
    mesh.m_indices = {3, 4, 5, 0, 1, 2};
    mz::test::cook(mesh);

    const split_mesh result = split(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(result.m_triangles.size(), 3U);
    for (const split_triangle &triangle : result.m_triangles) {
        EXPECT_EQ(triangle.m_source, 1U);
    }
}

// La UV y la normal se interpolan con el mismo t que la posición. En y = 0.5 el corte está a un
// cuarto de la arista que baja desde el vértice 0.
TEST(SplitTrianglesTest, TheAttributesAreInterpolatedAlongTheEdge) {
    slicing_memory memory;
    test_mesh mesh = pointing_up();
    mesh.m_vertices[0].m_uv = {0.0F, 0.0F};
    mesh.m_vertices[1].m_uv = {1.0F, 0.5F};
    mesh.m_vertices[0].m_normal = {0.0F, 0.0F, 1.0F};
    mesh.m_vertices[1].m_normal = {1.0F, 0.0F, 0.0F};

    const split_mesh result = split(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(result.m_vertices.size(), 2U);
    const mesh_vertex &vertex = result.m_vertices[0].m_vertex;
    EXPECT_FLOAT_EQ(vertex.m_uv.m_x, 0.25F);
    EXPECT_FLOAT_EQ(vertex.m_uv.m_y, 0.125F);
    // (0.25, 0, 0.75), llevada a largo 1.
    EXPECT_FLOAT_EQ(vertex.m_normal.m_x, 0.25F / std::sqrt(0.625F));
    EXPECT_FLOAT_EQ(vertex.m_normal.m_y, 0.0F);
    EXPECT_FLOAT_EQ(vertex.m_normal.m_z, 0.75F / std::sqrt(0.625F));
}

// Dos normales opuestas se anulan en el medio de la arista, y un vector sin largo no se puede
// normalizar: queda la del extremo de menor índice.
TEST(SplitTrianglesTest, OppositeNormalsFallBackToTheLowerEndpoint) {
    slicing_memory memory;
    test_mesh mesh = pointing_up();
    mesh.m_vertices[0].m_normal = {0.0F, 0.0F, 1.0F};
    mesh.m_vertices[1].m_normal = {0.0F, 0.0F, -1.0F};

    const split_mesh result = split(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(result.m_vertices.size(), 2U);
    EXPECT_TRUE(same_position(result.m_vertices[0].m_vertex.m_normal, {0.0F, 0.0F, 1.0F}));
}

// Dos normales casi opuestas dejan en el medio un resto de largo 0.000005, que sale del redondeo
// y no de la superficie. Normalizarlo daría (1, 0, 0), de costado: también queda la del extremo.
TEST(SplitTrianglesTest, AlmostOppositeNormalsFallBackToo) {
    slicing_memory memory;
    test_mesh mesh = pointing_up();
    mesh.m_vertices[0].m_normal = {0.0F, 0.0F, 1.0F};
    mesh.m_vertices[1].m_normal = {1e-5F, 0.0F, -1.0F};

    const split_mesh result = split(mesh, plane{up, 0.0F}, memory);

    ASSERT_EQ(result.m_vertices.size(), 2U);
    EXPECT_TRUE(same_position(result.m_vertices[0].m_vertex.m_normal, {0.0F, 0.0F, 1.0F}));
}

// Sin costura, los dos vecinos comparten el vértice nuevo de su arista: 3 en vez de 4.
TEST(SplitTrianglesTest, NeighborsWithoutASeamShareTheNewVertex) {
    slicing_memory memory;
    const split_mesh result = split(two_neighbors(), plane{up, 0.0F}, memory);
    EXPECT_EQ(result.m_triangles.size(), 6U);
    EXPECT_EQ(result.m_vertices.size(), 3U);
}

// La misma arista, ahora con una costura de UV: el segundo triángulo usa copias de los vértices
// 0 y 2. Hay un solo punto de corte y dos vértices nuevos sobre él, cada uno con la UV de su
// lado.
TEST(SplitTrianglesTest, ASeamGivesOneNewVertexPerSideOnTheSamePoint) {
    slicing_memory memory;
    test_mesh mesh = two_neighbors();
    mesh_vertex top = mesh.m_vertices[0];
    mesh_vertex bottom = mesh.m_vertices[2];
    top.m_uv = {1.0F, 0.0F};
    bottom.m_uv = {1.0F, 1.0F};
    // La copia de abajo va antes que la de arriba: el orden de las copias no coincide con el de
    // sus vértices soldados.
    mesh.m_vertices.push_back(bottom);
    mesh.m_vertices.push_back(top);
    mesh.m_indices = {0, 2, 1, 5, 3, 4};
    mz::test::cook(mesh);

    const split_mesh result = split(mesh, plane{up, 0.5F}, memory);

    ASSERT_EQ(result.m_vertices.size(), 4U);
    // El primer triángulo crea los de sus aristas 0–2 y 1–0; el segundo, los de 4–5 y 3–4.
    const mz::slicing::cut_vertex &right = result.m_vertices[0];
    const mz::slicing::cut_vertex &left = result.m_vertices[2];
    EXPECT_EQ(left.m_point, right.m_point);
    EXPECT_TRUE(same_position(left.m_vertex.m_position, right.m_vertex.m_position));
    EXPECT_FLOAT_EQ(right.m_vertex.m_uv.m_x, 0.0F);
    EXPECT_FLOAT_EQ(left.m_vertex.m_uv.m_x, 1.0F);
    // A un cuarto de la arista desde arriba, aunque la copia de arriba tenga el índice mayor.
    EXPECT_FLOAT_EQ(left.m_vertex.m_uv.m_y, 0.25F);
}

TEST(SplitTrianglesTest, GivesBackItsScratchMemory) {
    // Los pasos anteriores, con otra memoria: lo que se mide es solo de split_triangles.
    slicing_memory before;
    const test_mesh mesh = mz::test::cube();
    const signed_distances distances =
        classify_vertices(mesh.view(), plane{up, 0.0F}, before.m_out);
    const mesh_section section =
        find_section(mesh.view(), distances, before.m_out, before.m_scratch);

    slicing_memory memory;
    (void)split_triangles(mesh.view(), distances, section, memory.m_out, memory.m_scratch);
    EXPECT_GT(memory.m_scratch.first().peak(), 0U);
    EXPECT_EQ(memory.m_scratch.first().used(), 0U);
}

// Una sección calculada con otro plano nombra triángulos que estas distancias no cruzan.
TEST(SplitTrianglesDeathTest, TheSectionIsOfTheSameCut) {
    slicing_memory memory;
    const test_mesh mesh = pointing_up();
    const signed_distances distances =
        classify_vertices(mesh.view(), plane{up, 0.0F}, memory.m_out);
    const mesh_section section =
        find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    const signed_distances others = classify_vertices(mesh.view(), plane{up, 5.0F}, memory.m_out);
    EXPECT_DEATH(
        (void)split_triangles(mesh.view(), others, section, memory.m_out, memory.m_scratch),
        "el triángulo 0 está en la sección");
}

} // namespace
