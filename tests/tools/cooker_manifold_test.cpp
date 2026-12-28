#include "mz/cooker/error.h"
#include "mz/cooker/manifold.h"
#include "mz/cooker/mesh.h"
#include "mz/cooker/slicing.h"
#include "mz/core/mesh_format.h"
#include "mz/core/vec.h"
#include "mz/test/property.h"
#include "test_meshes.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::cooker::check_edges;
using mz::cooker::check_positions;
using mz::cooker::check_result;
using mz::cooker::check_shell_orientation;
using mz::cooker::check_triangles;
using mz::cooker::cook_error_kind;
using mz::cooker::find_shells;
using mz::cooker::mesh_data;
using mz::cooker::mesh_shells;
using mz::cooker::weld_positions;
using mz::core::mesh_vertex;
using mz::core::vec3;
using mz::test::append_cube;
using mz::test::at;
using mz::test::cube;
using mz::test::cubes;
using mz::test::flip_triangles_from;
using mz::test::remove_last_face;

using index_list = std::vector<std::uint32_t>;

void expect_error(const check_result &result, cook_error_kind kind, std::string_view detail) {
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().m_kind, kind) << describe(result.error().m_kind);
    EXPECT_EQ(result.error().m_detail, detail);
    // Estas funciones no saben de qué objeto es la malla.
    EXPECT_EQ(result.error().m_object, "");
}

// Las posiciones de los tests están en los ejes del engine, y las de los mensajes, en los de
// Blender: (x, y, z) → (−x, z, y).

// --- Posiciones ----------------------------------------------------------------------------

TEST(CheckPositionsTest, FinitePositionsPass) {
    constexpr float largest = std::numeric_limits<float>::max();
    EXPECT_TRUE(check_positions(std::array{at({largest, -largest, 0.0F})}).has_value());
    EXPECT_TRUE(check_positions({}).has_value());
}

// En cualquiera de los tres ejes, y con cualquiera de los dos infinitos.
TEST(CheckPositionsTest, ANanOrAnInfinityInAnyAxisIsAnError) {
    constexpr float infinity = std::numeric_limits<float>::infinity();
    for (const float bad : {std::numeric_limits<float>::quiet_NaN(), infinity, -infinity}) {
        for (const vec3 position :
             {vec3{bad, 1.0F, 2.0F}, vec3{1.0F, bad, 2.0F}, vec3{1.0F, 2.0F, bad}}) {
            const auto checked = check_positions(std::array{at(position)});
            ASSERT_FALSE(checked.has_value()) << bad;
            EXPECT_EQ(checked.error().m_kind, cook_error_kind::non_finite_position);
        }
    }
}

TEST(CheckPositionsTest, TheErrorCountsThemAndLocatesTheFirst) {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float infinity = std::numeric_limits<float>::infinity();
    expect_error(check_positions(std::array{at({1.0F, 1.0F, 1.0F}), at({1.0F, 2.0F, nan}),
                                            at({infinity, 0.0F, 0.0F})}),
                 cook_error_kind::non_finite_position,
                 "hay 2; la primera, la del vértice 1 del glTF, es (-1, nan, 2) en los ejes de "
                 "Blender");
}

// --- Triángulos ----------------------------------------------------------------------------

check_result check_one_triangle(vec3 a, vec3 b, vec3 c) {
    return check_triangles(std::array{at(a), at(b), at(c)}, index_list{0, 1, 2});
}

TEST(CheckTrianglesTest, TrianglesWithAreaPass) {
    const mesh_data mesh = cube();
    EXPECT_TRUE(check_triangles(mesh.m_vertices, mesh.m_indices).has_value());
    EXPECT_TRUE(check_triangles({}, {}).has_value());
}

// En cada uno de los tres planos: cada componente del producto cruz puede ser la única que no
// es cero.
TEST(CheckTrianglesTest, ATriangleInAnyPlaneHasArea) {
    const vec3 origin{0.0F, 0.0F, 0.0F};
    const vec3 x{1.0F, 0.0F, 0.0F};
    const vec3 y{0.0F, 1.0F, 0.0F};
    const vec3 z{0.0F, 0.0F, 1.0F};
    EXPECT_TRUE(check_one_triangle(origin, x, y).has_value());
    EXPECT_TRUE(check_one_triangle(origin, y, z).has_value());
    EXPECT_TRUE(check_one_triangle(origin, z, x).has_value());
}

// Dos vértices del glTF en el mismo punto, en cualquiera de los tres lados del triángulo.
TEST(CheckTrianglesTest, TwoVerticesAtTheSamePointAreAnError) {
    const vec3 a{0.1F, 0.2F, 0.3F};
    const vec3 b{0.7F, -0.4F, 5.1F};
    for (const auto &[p, q, r] : {std::array{a, a, b}, std::array{a, b, a}, std::array{b, a, a}}) {
        const auto checked = check_one_triangle(p, q, r);
        ASSERT_FALSE(checked.has_value());
        EXPECT_EQ(checked.error().m_kind, cook_error_kind::degenerate_triangle);
    }
}

TEST(CheckTrianglesTest, TheErrorCountsThemAndLocatesTheFirst) {
    const std::array vertices{at({0.0F, 0.0F, 0.0F}), at({1.0F, 2.0F, 3.0F}),
                              at({2.0F, 4.0F, 6.0F}), at({0.0F, 1.0F, 0.0F})};
    // El primero tiene área; el segundo está alineado, y el tercero repite un vértice.
    expect_error(
        check_triangles(vertices, index_list{0, 1, 3, 0, 1, 2, 3, 3, 0}),
        cook_error_kind::degenerate_triangle,
        "hay 2; el primero tiene sus vértices en (0, 0, 0), (-1, 3, 2) y (-2, 6, 4) en los "
        "ejes de Blender");
}

// Tres múltiplos exactos de (3, 5, 7), a escalas muy distintas. En float, las restas redondean en
// los tres ejes, y el triángulo parece tener área.
TEST(CheckTrianglesTest, AlignedPointsAtDifferentScalesHaveNoArea) {
    constexpr float tiny = 0x1p-24F;
    const auto checked = check_one_triangle({3.0F * tiny, 5.0F * tiny, 7.0F * tiny},
                                            {3.0F, 5.0F, 7.0F}, {6.0F, 10.0F, 14.0F});
    ASSERT_FALSE(checked.has_value());
    EXPECT_EQ(checked.error().m_kind, cook_error_kind::degenerate_triangle);
}

// Un triángulo de 11 m de largo y menos de una milésima de milímetro de alto. En float parece
// de área cero: 8193 · 8191 = 2²⁶ − 1 redondea a 2²⁶, que es 8192 · 8192.
TEST(CheckTrianglesTest, AVeryThinTriangleHasArea) {
    constexpr float scale = 0x1p-10F;
    EXPECT_TRUE(check_one_triangle({0.0F, 0.0F, 0.0F}, {8193.0F * scale, 8192.0F * scale, 0.0F},
                                   {8192.0F * scale, 8191.0F * scale, 0.0F})
                    .has_value());
}

TEST(CheckTrianglesDeathTest, AnIncompleteTriangleAborts) {
    const std::array vertices{at({0.0F, 0.0F, 0.0F})};
    EXPECT_DEATH(static_cast<void>(check_triangles(vertices, index_list{0, 0})),
                 "2 índices no son triángulos");
}

// --- Aristas -------------------------------------------------------------------------------

check_result edges_of(const mesh_data &mesh) {
    const index_list weld = weld_positions(mesh.m_vertices);
    return check_edges(mesh.m_vertices, mesh.m_indices, weld, find_shells(mesh.m_indices, weld));
}

// Suma un triángulo con sus propios vértices, como los de una costura.
void append_triangle(mesh_data &mesh, vec3 a, vec3 b, vec3 c) {
    for (const vec3 position : {a, b, c}) {
        mesh.m_indices.push_back(static_cast<std::uint32_t>(mesh.m_vertices.size()));
        mesh.m_vertices.push_back(at(position));
    }
}

// Las 6 caras no comparten ningún vértice del glTF: sin el índice soldado, todas las aristas de
// los bordes parecerían abiertas.
TEST(CheckEdgesTest, AClosedCubePasses) {
    EXPECT_TRUE(edges_of(cube()).has_value());
    EXPECT_TRUE(edges_of({}).has_value());
}

// Sin la cara de −Z quedan abiertos sus 4 lados.
TEST(CheckEdgesTest, AMissingFaceIsAHole) {
    mesh_data mesh = cube();
    remove_last_face(mesh);
    expect_error(edges_of(mesh), cook_error_kind::open_edge,
                 "hay 4; la primera, en la cáscara 0, va de (-1, -1, -1) a (-1, -1, 1) en los ejes "
                 "de Blender");
}

// La arista de x = 1, z = −1 queda con tres triángulos, y el de más deja otras dos abiertas: el
// error es el de los tres, que es el que dice qué borrar.
TEST(CheckEdgesTest, AThirdTriangleOnAnEdgeIsAnError) {
    mesh_data mesh = cube();
    append_triangle(mesh, {1.0F, -1.0F, -1.0F}, {1.0F, 1.0F, -1.0F}, {3.0F, 0.0F, -1.0F});
    expect_error(edges_of(mesh), cook_error_kind::non_manifold_edge,
                 "hay 1; la primera, con 3 triángulos, en la cáscara 0, va de (-1, -1, -1) a "
                 "(-1, -1, 1) en los ejes de Blender");
}

TEST(CheckEdgesTest, TwoCubesTouchingAlongAnEdgeShareItFourTimes) {
    expect_error(edges_of(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 0.0F}})),
                 cook_error_kind::non_manifold_edge,
                 "hay 1; la primera, con 4 triángulos, en la cáscara 0, va de (-1, -1, 1) a "
                 "(-1, 1, 1) en los ejes de Blender");
}

// Una copia olvidada en el mismo lugar: las 18 aristas del cubo (12 lados y 6 diagonales) tienen
// 4 triángulos.
TEST(CheckEdgesTest, ACopyInTheSamePlaceSharesEveryEdge) {
    const auto checked =
        edges_of(cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{0.0F, 0.0F, 0.0F}}));
    ASSERT_FALSE(checked.has_value());
    EXPECT_EQ(checked.error().m_kind, cook_error_kind::non_manifold_edge);
    EXPECT_TRUE(checked.error().m_detail.starts_with("hay 18; la primera, con 4 triángulos"));
}

// La cara de −Z al revés recorre sus 4 lados en el mismo sentido que sus vecinas. Su diagonal
// sigue bien: sus dos triángulos se dieron vuelta juntos.
TEST(CheckEdgesTest, AFlippedFaceIsAnError) {
    mesh_data mesh = cube();
    flip_triangles_from(mesh, 10);
    expect_error(edges_of(mesh), cook_error_kind::inconsistent_winding,
                 "hay 4; la primera, en la cáscara 0, va de (-1, -1, -1) a (-1, -1, 1) en los ejes "
                 "de Blender");
}

// Un cuadrado suelto con un triángulo al revés: la diagonal es el error, aunque los 4 lados
// también estén abiertos.
TEST(CheckEdgesTest, AFlippedTriangleWinsOverAHole) {
    mesh_data mesh;
    append_triangle(mesh, {0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 0.0F});
    append_triangle(mesh, {0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, {1.0F, 1.0F, 0.0F});
    expect_error(edges_of(mesh), cook_error_kind::inconsistent_winding,
                 "hay 1; la primera, en la cáscara 0, va de (0, 0, 0) a (-1, 0, 1) en los ejes de "
                 "Blender");
}

// El mensaje nombra la cáscara del defecto, no la primera de la malla.
TEST(CheckEdgesTest, TheErrorNamesTheShellOfTheEdge) {
    mesh_data mesh = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{5.0F, 0.0F, 0.0F}});
    remove_last_face(mesh);
    expect_error(edges_of(mesh), cook_error_kind::open_edge,
                 "hay 4; la primera, en la cáscara 1, va de (-6, -1, -1) a (-6, -1, 1) en los ejes "
                 "de Blender");
}

// Dos cubos que se tocan solo en una esquina son una sola cáscara, y pasan: cada arista sigue
// teniendo sus dos triángulos, así que todo contorno del corte cierra.
TEST(CheckEdgesTest, TwoCubesTouchingAtACornerPass) {
    const mesh_data pair = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{2.0F, 2.0F, 2.0F}});

    const index_list weld = weld_positions(pair.m_vertices);
    ASSERT_EQ(find_shells(pair.m_indices, weld).m_count, 1U);
    EXPECT_TRUE(edges_of(pair).has_value());
}

// Dos vértices separados por el float siguiente no se sueldan, y dejan una rendija. El mensaje
// da todos los decimales: con menos, los dos puntos se verían iguales.
TEST(CheckEdgesTest, AlmostTouchingVerticesLeaveAHole) {
    mesh_data mesh = cube();
    mesh.m_vertices[0].m_position.m_x = std::nextafter(1.0F, 2.0F);
    expect_error(edges_of(mesh), cook_error_kind::open_edge,
                 "hay 4; la primera, en la cáscara 0, va de (-1.0000001, 1, -1) a (-1, -1, -1) en "
                 "los ejes de Blender");
}

// Un triángulo con dos vértices soldados tiene una arista de un punto a sí mismo: check_triangles
// lo rechaza antes, y llamar en otro orden es un error del programador.
TEST(CheckEdgesDeathTest, ADegenerateTriangleAborts) {
    mesh_data mesh;
    append_triangle(mesh, {0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F});
    EXPECT_DEATH(static_cast<void>(edges_of(mesh)), "el triángulo 0 repite el vértice soldado 0");
}

// La definición, contando los triángulos de cada par de vértices uno por uno. Las mallas son
// tetraedros cerrados sobre 7 puntos, con triángulos que se dan vuelta, se quitan o se repiten al
// azar: así salen mallas buenas y los tres errores.
TEST(CheckEdgesProperty, MatchesCountingEveryPairOfVertices) {
    constexpr std::uint32_t points = 7;
    std::vector<mesh_vertex> vertices;
    index_list weld;
    for (std::uint32_t v = 0; v < points; ++v) {
        vertices.push_back(at({static_cast<float>(v), 0.0F, 0.0F}));
        weld.push_back(v);
    }
    const mesh_shells shells{.m_vertex_shells = index_list(points, 0), .m_count = 1};

    mz::test::property_rng rng;
    std::set<std::optional<cook_error_kind>> seen;
    for (int run = 0; run < 500; ++run) {
        index_list indices;
        const std::uint32_t count = 1 + (rng.next_u32() % 2);
        for (std::uint32_t i = 0; i < count; ++i) {
            // El segundo tetraedro comparte el vértice 3 con el primero, o también el 2.
            const std::uint32_t first = i * (2 + (rng.next_u32() % 2));
            for (const auto &triangle : {std::array{0U, 2U, 1U}, std::array{0U, 1U, 3U},
                                         std::array{0U, 3U, 2U}, std::array{1U, 2U, 3U}}) {
                const std::uint32_t change = rng.next_u32() % 24;
                const std::uint32_t copies = change == 0 ? 0 : (change == 1 ? 2 : 1);
                for (std::uint32_t copy = 0; copy < copies; ++copy) {
                    const bool flipped = change == 2;
                    indices.push_back(first + triangle[0]);
                    indices.push_back(first + triangle[flipped ? 2 : 1]);
                    indices.push_back(first + triangle[flipped ? 1 : 2]);
                }
            }
        }

        std::size_t crowded = 0;
        std::size_t same_way = 0;
        std::size_t open = 0;
        for (std::uint32_t a = 0; a < points; ++a) {
            for (std::uint32_t b = a + 1; b < points; ++b) {
                std::size_t forward = 0;
                std::size_t backward = 0;
                for (std::size_t t = 0; t < indices.size(); t += 3) {
                    for (std::size_t k = 0; k < 3; ++k) {
                        const std::uint32_t from = indices[t + k];
                        const std::uint32_t to = indices[t + ((k + 1) % 3)];
                        forward += (from == a && to == b) ? 1U : 0U;
                        backward += (from == b && to == a) ? 1U : 0U;
                    }
                }
                crowded += forward + backward > 2 ? 1U : 0U;
                same_way += forward + backward == 2 && forward != 1 ? 1U : 0U;
                open += forward + backward == 1 ? 1U : 0U;
            }
        }
        std::optional<cook_error_kind> expected;
        std::size_t defects = 0;
        if (crowded > 0) {
            expected = cook_error_kind::non_manifold_edge;
            defects = crowded;
        } else if (same_way > 0) {
            expected = cook_error_kind::inconsistent_winding;
            defects = same_way;
        } else if (open > 0) {
            expected = cook_error_kind::open_edge;
            defects = open;
        }
        seen.insert(expected);

        const auto checked = check_edges(vertices, indices, weld, shells);
        ASSERT_EQ(checked.has_value(), !expected.has_value()) << "corrida " << run;
        if (expected.has_value()) {
            ASSERT_EQ(checked.error().m_kind, *expected) << "corrida " << run;
            ASSERT_TRUE(checked.error().m_detail.starts_with(std::format("hay {};", defects)))
                << "corrida " << run << ": " << checked.error().m_detail;
        }
    }
    // Las corridas pasaron por los cuatro resultados: ninguno, y los tres errores.
    EXPECT_EQ(seen.size(), 4U);
}

// --- Orientación ---------------------------------------------------------------------------

check_result orientation_of(const mesh_data &mesh) {
    return check_shell_orientation(mesh.m_vertices, mesh.m_indices,
                                   find_shells(mesh.m_indices, weld_positions(mesh.m_vertices)));
}

TEST(CheckShellOrientationTest, FacesPointingOutPass) {
    EXPECT_TRUE(orientation_of(cube()).has_value());
    EXPECT_TRUE(orientation_of({}).has_value());
}

// El volumen no depende de dónde está la pieza: el origen puede quedar lejos y afuera.
TEST(CheckShellOrientationTest, APieceAwayFromTheOriginPasses) {
    EXPECT_TRUE(orientation_of(cubes(std::array{vec3{1000.0F, -2000.0F, 3000.0F}})).has_value());
}

// Todas las aristas de un cubo dado vuelta cumplen: solo este chequeo lo ve.
TEST(CheckShellOrientationTest, AnInsideOutCubeIsAnError) {
    mesh_data mesh = cube();
    flip_triangles_from(mesh, 0);
    ASSERT_TRUE(edges_of(mesh).has_value());
    expect_error(orientation_of(mesh), cook_error_kind::inverted_shell,
                 "hay 1; la primera es la cáscara 0, que pasa por (-1, 1, -1) en los ejes de "
                 "Blender");
}

// Cada cáscara se mide sola: sumadas, el cubo grande taparía al que está al revés. Hay dos al
// revés, y el mensaje nombra la primera.
TEST(CheckShellOrientationTest, EachShellIsMeasuredOnItsOwn) {
    mesh_data mesh = cubes(std::array{vec3{0.0F, 0.0F, 0.0F}, vec3{5.0F, 0.0F, 0.0F},
                                      vec3{0.0F, 5.0F, 0.0F}, vec3{0.0F, 0.0F, 5.0F}});
    flip_triangles_from(mesh, 12);
    flip_triangles_from(mesh, 36);
    expect_error(orientation_of(mesh), cook_error_kind::inverted_shell,
                 "hay 2; la primera es la cáscara 1, que pasa por (-6, 1, -1) en los ejes de "
                 "Blender");
}

// Dos triángulos espalda con espalda: cada arista cumple, pero no encierran nada.
TEST(CheckShellOrientationTest, AFlatDoubleSidedSheetIsAnError) {
    mesh_data mesh;
    append_triangle(mesh, {0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    append_triangle(mesh, {0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F});
    ASSERT_TRUE(edges_of(mesh).has_value());

    const auto checked = orientation_of(mesh);
    ASSERT_FALSE(checked.has_value());
    EXPECT_EQ(checked.error().m_kind, cook_error_kind::inverted_shell);
}

} // namespace
