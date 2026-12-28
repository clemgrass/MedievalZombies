#include "mz/cooker/error.h"
#include "mz/cooker/mesh.h"
#include "mz/cooker/slicing.h"
#include "mz/core/mesh_format.h"
#include "mz/core/scalar.h"
#include "mz/core/vec.h"
#include "mz/test/property.h"
#include "test_meshes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <set>
#include <vector>

namespace {

using mz::cooker::cook_error_kind;
using mz::cooker::find_shells;
using mz::cooker::make_slicing_data;
using mz::cooker::mesh_data;
using mz::cooker::mesh_shells;
using mz::cooker::weld_positions;
using mz::core::mesh_vertex;
using mz::core::vec3;
using mz::test::at;
using mz::test::cube;
using mz::test::cubes;
using mz::test::flip_triangles_from;
using mz::test::remove_last_face;

using index_list = std::vector<std::uint32_t>;

// Cuántos vértices quedan después de soldar.
std::size_t distinct(const index_list &weld) {
    return std::set<std::uint32_t>(weld.begin(), weld.end()).size();
}

// --- El índice soldado ---------------------------------------------------------------------

// Los puntos A, B, A, C, B: los repetidos apuntan a la primera vez que apareció el suyo.
TEST(WeldPositionsTest, EachVertexPointsToTheFirstOneAtItsPosition) {
    const mesh_vertex a = at({1.0F, 2.0F, 3.0F});
    const mesh_vertex b = at({1.0F, 2.0F, 4.0F});
    const mesh_vertex c = at({0.0F, 2.0F, 3.0F});

    EXPECT_EQ(weld_positions(std::array{a, b, a, c, b}), (index_list{0, 1, 0, 3, 1}));
}

// Una costura: la misma posición con otra normal o con otra UV. Es lo que glTF separa y el
// corte tiene que volver a unir.
TEST(WeldPositionsTest, ASeamInTheNormalOrTheUvIsWelded) {
    const mesh_vertex original = at({1.0F, 2.0F, 3.0F});
    mesh_vertex other_normal = original;
    other_normal.m_normal = {1.0F, 0.0F, 0.0F};
    mesh_vertex other_uv = original;
    other_uv.m_uv = {0.5F, 0.5F};

    EXPECT_EQ(weld_positions(std::array{original, other_normal, other_uv}), (index_list{0, 0, 0}));
}

// Sin tolerancia: el float siguiente ya es otro punto, en cualquiera de los tres ejes.
TEST(WeldPositionsTest, TheNextFloatIsAnotherPoint) {
    const float next = std::nextafter(1.0F, 2.0F);

    EXPECT_EQ(weld_positions(std::array{at({1.0F, 1.0F, 1.0F}), at({next, 1.0F, 1.0F}),
                                        at({1.0F, next, 1.0F}), at({1.0F, 1.0F, next})}),
              (index_list{0, 1, 2, 3}));
}

TEST(WeldPositionsTest, ACubeWeldsToItsEightCorners) {
    const mesh_data mesh = cube();

    ASSERT_EQ(mesh.m_vertices.size(), 24U);
    EXPECT_EQ(distinct(weld_positions(mesh.m_vertices)), 8U);
}

// Dos cubos que se tocan en una arista comparten sus 2 extremos: 8 + 8 − 2 = 14. Soldar no
// rechaza nada: esa arista queda con cuatro caras, y la rechaza check_edges.
TEST(WeldPositionsTest, TwoCubesTouchingAlongAnEdgeWeldThere) {
    const mesh_data pair = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 0.0F}});

    ASSERT_EQ(pair.m_vertices.size(), 48U);
    EXPECT_EQ(distinct(weld_positions(pair.m_vertices)), 14U);
}

TEST(WeldPositionsTest, NoVerticesGiveAnEmptyIndex) { EXPECT_TRUE(weld_positions({}).empty()); }

// La definición, al pie de la letra: comparar cada vértice con todos los anteriores. Es O(n²),
// así que el cocinador no la usa, pero sirve para revisar a la que sí. Los puntos salen de una
// grilla de 3×3×3, para que se repitan mucho, y nunca son cero.
TEST(WeldPositionsProperty, MatchesTheBruteForceDefinition) {
    mz::test::property_rng rng;
    const auto coordinate = [&rng] { return 1.0F + static_cast<float>(rng.next_u32() % 3); };
    for (int run = 0; run < 200; ++run) {
        std::vector<mesh_vertex> vertices;
        const std::uint32_t count = rng.next_u32() % 60;
        for (std::uint32_t i = 0; i < count; ++i) {
            const float x = coordinate();
            const float y = coordinate();
            const float z = coordinate();
            vertices.push_back(at({x, y, z}));
        }

        index_list expected;
        for (const mesh_vertex &v : vertices) {
            std::uint32_t first = 0;
            while (!mz::core::exactly_equal(vertices[first].m_position.m_x, v.m_position.m_x) ||
                   !mz::core::exactly_equal(vertices[first].m_position.m_y, v.m_position.m_y) ||
                   !mz::core::exactly_equal(vertices[first].m_position.m_z, v.m_position.m_z)) {
                ++first;
            }
            expected.push_back(first);
        }
        ASSERT_EQ(weld_positions(vertices), expected) << "corrida " << run;
    }
}

// --- Las cáscaras --------------------------------------------------------------------------

mesh_shells shells_of(const mesh_data &mesh) {
    return find_shells(mesh.m_indices, weld_positions(mesh.m_vertices));
}

// `count` copias de cada número: la cáscara de los vértices de varios cubos seguidos.
index_list repeated(std::initializer_list<std::uint32_t> values, std::size_t count) {
    index_list out;
    for (const std::uint32_t value : values) {
        out.insert(out.end(), count, value);
    }
    return out;
}

// Las 6 caras no comparten ningún índice: solo el índice soldado las une.
TEST(FindShellsTest, ACubeIsOneShell) {
    const mesh_shells shells = shells_of(cube());

    EXPECT_EQ(shells.m_count, 1U);
    EXPECT_EQ(shells.m_vertex_shells, repeated({0}, 24));
}

TEST(FindShellsTest, TwoSeparateCubesAreTwoShells) {
    const mesh_shells shells =
        shells_of(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{5.0F, 0.0F, 0.0F}}));

    EXPECT_EQ(shells.m_count, 2U);
    EXPECT_EQ(shells.m_vertex_shells, repeated({0, 1}, 24));
}

// Que dos piezas se superpongan no las une: cuenta compartir un vértice, no el espacio.
TEST(FindShellsTest, OverlappingCubesAreStillTwoShells) {
    const mesh_shells shells =
        shells_of(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{1.0F, 1.0F, 1.0F}}));

    EXPECT_EQ(shells.m_count, 2U);
}

TEST(FindShellsTest, TwoCubesTouchingAlongAnEdgeAreOneShell) {
    const mesh_shells shells =
        shells_of(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 0.0F}}));

    EXPECT_EQ(shells.m_count, 1U);
    EXPECT_EQ(shells.m_vertex_shells, repeated({0, 0}, 24));
}

// Una esquina alcanza: 8 + 8 − 1 = 15 vértices soldados y una sola cáscara.
TEST(FindShellsTest, TwoCubesTouchingAtACornerAreOneShell) {
    const mesh_data pair = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 2.0F}});

    EXPECT_EQ(distinct(weld_positions(pair.m_vertices)), 15U);
    EXPECT_EQ(shells_of(pair).m_count, 1U);
}

// El tercer cubo toca a los dos primeros, que estaban separados: unir dos cáscaras que ya
// existían también junta a todos sus vértices.
TEST(FindShellsTest, ACubeInTheMiddleJoinsTwoShells) {
    const mesh_shells shells = shells_of(
        cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{4.0F, 4.0F, 0.0F}, vec3{2.0F, 2.0F, 0.0F}}));

    EXPECT_EQ(shells.m_count, 1U);
    EXPECT_EQ(shells.m_vertex_shells, repeated({0, 0, 0}, 24));
}

// Los números salen del orden de los triángulos, no del de los vértices: con los triángulos
// del segundo cubo primero, ese es la cáscara 0.
TEST(FindShellsTest, ShellsAreNumberedInTriangleOrder) {
    mesh_data pair = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{5.0F, 0.0F, 0.0F}});
    std::ranges::rotate(pair.m_indices, pair.m_indices.begin() + 36);

    const mesh_shells shells = shells_of(pair);
    EXPECT_EQ(shells.m_count, 2U);
    EXPECT_EQ(shells.m_vertex_shells, repeated({1, 0}, 24));
}

TEST(FindShellsTest, NoTrianglesGiveNoShells) {
    const mesh_shells shells = find_shells({}, {});

    EXPECT_EQ(shells.m_count, 0U);
    EXPECT_TRUE(shells.m_vertex_shells.empty());
}

// Quien llama tiene que revisar la malla antes (lo hace make_slicing_data). Si no, aborta: un
// vértice sin triángulos no es de ninguna cáscara, y su número quedaría mal escrito en el
// asset.
TEST(FindShellsDeathTest, AnUnusedVertexAborts) {
    const index_list indices{0, 1, 2};
    const index_list weld{0, 1, 2, 3};
    EXPECT_DEATH(static_cast<void>(find_shells(indices, weld)),
                 "el vértice 3 no está en ningún triángulo");
}

TEST(FindShellsDeathTest, AnIncompleteTriangleAborts) {
    const index_list indices{0, 1, 2, 0};
    const index_list weld{0, 1, 2};
    EXPECT_DEATH(static_cast<void>(find_shells(indices, weld)), "4 índices no son triángulos");
}

// Triángulos al azar sobre pocos vértices, contra otra forma de calcular lo mismo: pasar el
// número más chico de vecino en vecino hasta que nada cambie. Es lento y no usa union-find.
TEST(FindShellsProperty, MatchesPropagatingTheSmallestVertex) {
    mz::test::property_rng rng;
    for (int run = 0; run < 200; ++run) {
        // Cada vértice está en su triángulo; soldar al azar a uno anterior es lo que une.
        const std::uint32_t triangles = 1 + (rng.next_u32() % 20);
        index_list indices;
        index_list weld;
        for (std::uint32_t v = 0; v < 3 * triangles; ++v) {
            indices.push_back(v);
            const bool welded = v > 0 && rng.next_u32() % 4 == 0;
            weld.push_back(welded ? weld[rng.next_u32() % v] : v);
        }

        index_list smallest = weld;
        for (bool changed = true; changed;) {
            changed = false;
            for (std::size_t t = 0; t < indices.size(); t += 3) {
                const std::array corners{weld[t], weld[t + 1], weld[t + 2]};
                const std::uint32_t low =
                    std::min({smallest[corners[0]], smallest[corners[1]], smallest[corners[2]]});
                for (const std::uint32_t corner : corners) {
                    changed = changed || smallest[corner] != low;
                    smallest[corner] = low;
                }
            }
        }
        // Los triángulos van en el orden de los vértices: el número de una cáscara es cuántas
        // distintas aparecieron antes.
        index_list order;
        index_list expected;
        for (const std::uint32_t welded : weld) {
            const auto found = std::ranges::find(order, smallest[welded]);
            expected.push_back(static_cast<std::uint32_t>(found - order.begin()));
            if (found == order.end()) {
                order.push_back(smallest[welded]);
            }
        }

        const mesh_shells shells = find_shells(indices, weld);
        ASSERT_EQ(shells.m_vertex_shells, expected) << "corrida " << run;
        ASSERT_EQ(shells.m_count, order.size()) << "corrida " << run;
    }
}

// --- Los datos del corte -------------------------------------------------------------------

TEST(MakeSlicingDataTest, GivesTheWeldAndTheShells) {
    const mesh_data pair = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{5.0F, 0.0F, 0.0F}});

    const auto data = make_slicing_data(pair.m_vertices, pair.m_indices);
    ASSERT_TRUE(data.has_value());
    EXPECT_EQ(data.value().m_weld, weld_positions(pair.m_vertices));
    EXPECT_EQ(distinct(data.value().m_weld), 16U);
    EXPECT_EQ(data.value().m_shells.m_count, 2U);
    EXPECT_EQ(data.value().m_shells.m_vertex_shells, repeated({0, 1}, 24));
}

// `count` vértices, todos en el mismo punto y todos usados por algún triángulo. Al soldarlos
// queda uno solo: si el límite contara los soldados, ninguna de estas mallas lo pasaría.
mesh_data crowded_point(std::uint32_t count) {
    mesh_data mesh;
    mesh.m_vertices.assign(count, at({1.0F, 1.0F, 1.0F}));
    for (std::uint32_t v = 0; v < count; ++v) {
        mesh.m_indices.insert(mesh.m_indices.end(), 3, v);
    }
    return mesh;
}

// Una malla válida con `count` tetraedros separados, de 4 vértices y 4 triángulos cada uno. Van
// en una grilla de a 2 m, y sus lados miden 1 m: no se tocan.
mesh_data tetrahedra(std::uint32_t count) {
    mesh_data mesh;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t row = i / 32;
        const std::uint32_t layer = row / 32;
        const vec3 corner{2.0F * static_cast<float>(i % 32), 2.0F * static_cast<float>(row % 32),
                          2.0F * static_cast<float>(layer)};
        const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
        for (const vec3 offset : {vec3{0.0F, 0.0F, 0.0F}, vec3{1.0F, 0.0F, 0.0F},
                                  vec3{0.0F, 1.0F, 0.0F}, vec3{0.0F, 0.0F, 1.0F}}) {
            mesh.m_vertices.push_back(at(corner + offset));
        }
        // Las 4 caras, en orden antihorario vistas desde afuera.
        for (const std::uint32_t v : {0U, 2U, 1U, 0U, 1U, 3U, 0U, 3U, 2U, 1U, 2U, 3U}) {
            mesh.m_indices.push_back(first + v);
        }
    }
    return mesh;
}

// El índice más alto de 65 536 vértices es 65 535, que cabe justo en 16 bits.
TEST(MakeSlicingDataTest, SixteenBitsOfVerticesFit) {
    const mesh_data mesh = tetrahedra(16'384);

    ASSERT_EQ(mesh.m_vertices.size(), 65'536U);
    EXPECT_TRUE(make_slicing_data(mesh.m_vertices, mesh.m_indices).has_value());
}

// El límite se revisa antes que todo lo demás: ningún triángulo de esta malla tiene área.
TEST(MakeSlicingDataTest, OneMoreVertexDoesNotFit) {
    const mesh_data mesh = crowded_point(65'537);

    const auto data = make_slicing_data(mesh.m_vertices, mesh.m_indices);
    ASSERT_FALSE(data.has_value());
    EXPECT_EQ(data.error().m_kind, cook_error_kind::too_many_vertices);
    EXPECT_EQ(data.error().m_detail, "tiene 65537");
}

// Un vértice sin triángulos no es de ninguna cáscara, aunque esté en el mismo punto que uno
// que sí se usa.
TEST(MakeSlicingDataTest, AVertexThatNoTriangleUsesIsAnError) {
    mesh_data mesh = cube();
    mesh.m_vertices.push_back(at({5.0F, 5.0F, 5.0F}));
    mesh.m_vertices.push_back(mesh.m_vertices.front());

    const auto data = make_slicing_data(mesh.m_vertices, mesh.m_indices);
    ASSERT_FALSE(data.has_value());
    EXPECT_EQ(data.error().m_kind, cook_error_kind::unused_vertex);
    EXPECT_EQ(data.error().m_detail, "hay 2");
}

// Los chequeos corren en orden, y gana el primero que falla. Se parte de una malla con todos
// los defectos y se arreglan de a uno: cada arreglo deja ver el siguiente. Entre las aristas,
// gana la causa: un triángulo de más también deja aristas abiertas.
TEST(MakeSlicingDataTest, TheFirstCheckThatFailsNamesTheError) {
    mesh_data mesh = cube();
    const auto kind = [&mesh] {
        const auto data = make_slicing_data(mesh.m_vertices, mesh.m_indices);
        EXPECT_FALSE(data.has_value());
        return data.has_value() ? cook_error_kind::cannot_write : data.error().m_kind;
    };
    flip_triangles_from(mesh, 0);

    // Un triángulo más sobre la arista (1, −1, −1)–(1, 1, −1) del cubo, uno sin área y un
    // vértice suelto con un NaN.
    const auto fin = static_cast<std::uint32_t>(mesh.m_vertices.size());
    mesh.m_vertices.insert(
        mesh.m_vertices.end(),
        {at({1.0F, -1.0F, -1.0F}), at({1.0F, 1.0F, -1.0F}), at({3.0F, 0.0F, -1.0F})});
    mesh.m_indices.insert(mesh.m_indices.end(), {fin, fin + 1, fin + 2, fin, fin, fin});
    mesh.m_vertices.push_back(at({std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}));

    EXPECT_EQ(kind(), cook_error_kind::non_finite_position);
    mesh.m_vertices.back() = at({9.0F, 9.0F, 9.0F});
    EXPECT_EQ(kind(), cook_error_kind::unused_vertex);
    mesh.m_vertices.pop_back();
    EXPECT_EQ(kind(), cook_error_kind::degenerate_triangle);
    mesh.m_indices.resize(mesh.m_indices.size() - 3);
    EXPECT_EQ(kind(), cook_error_kind::non_manifold_edge);
    mesh.m_indices.resize(mesh.m_indices.size() - 3);
    mesh.m_vertices.resize(fin);
    EXPECT_EQ(kind(), cook_error_kind::inverted_shell);
    flip_triangles_from(mesh, 0);
    EXPECT_TRUE(make_slicing_data(mesh.m_vertices, mesh.m_indices).has_value());
}

// Dos piezas que se tocan en una arista son una sola cáscara, y esa arista tiene cuatro caras.
TEST(MakeSlicingDataTest, TwoCubesTouchingAlongAnEdgeAreRejected) {
    const mesh_data pair = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 0.0F}});

    const auto data = make_slicing_data(pair.m_vertices, pair.m_indices);
    ASSERT_FALSE(data.has_value());
    EXPECT_EQ(data.error().m_kind, cook_error_kind::non_manifold_edge);
}

TEST(MakeSlicingDataTest, AnOpenMeshIsRejected) {
    mesh_data mesh = cube();
    remove_last_face(mesh);

    const auto data = make_slicing_data(mesh.m_vertices, mesh.m_indices);
    ASSERT_FALSE(data.has_value());
    EXPECT_EQ(data.error().m_kind, cook_error_kind::open_edge);
}

} // namespace
