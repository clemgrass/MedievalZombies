#include "mz/slicing/triangulate.h"

#include "test_meshes.h"

#include "mz/core/vec.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <utility>
#include <vector>

namespace {

using mz::core::vec2;
using mz::slicing::triangulate_polygon;
using mz::slicing::triangulation;
using mz::test::slicing_memory;

using polygon = std::vector<vec2>;

// El área con signo: positiva si a, b, c giran en sentido antihorario.
float signed_area(vec2 a, vec2 b, vec2 c) {
    const vec2 ab = b - a;
    const vec2 ac = c - a;
    return 0.5F * (ab.m_x * ac.m_y - ab.m_y * ac.m_x);
}

// La fórmula del cordón (shoelace), que no depende de ninguna triangulación.
float signed_area(const polygon &points) {
    float twice = 0.0F;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const vec2 a = points[i];
        const vec2 b = points[(i + 1) % points.size()];
        twice += a.m_x * b.m_y - a.m_y * b.m_x;
    }
    return 0.5F * twice;
}

std::vector<float> areas_of(const polygon &points, const triangulation &result) {
    std::vector<float> areas;
    for (const auto &[a, b, c] : result.m_triangles) {
        areas.push_back(signed_area(points[a], points[b], points[c]));
    }
    return areas;
}

// Lo que mantiene cerrado el pedazo, y que vale para cualquier polígono: n − 2 triángulos, cada
// arista del polígono en uno solo y en su sentido, y cada diagonal en dos, una vez en cada
// sentido. Se mira por número de punto y no por posición: así también vale con puntos repetidos.
void expect_covers_every_edge(const polygon &points, const triangulation &result) {
    ASSERT_EQ(result.m_triangles.size(), points.size() - 2);
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> balance;
    const auto add = [&balance](std::uint32_t from, std::uint32_t to) {
        ASSERT_NE(from, to);
        const auto [low, high] = std::minmax(from, to);
        balance[{low, high}] += from == low ? 1 : -1;
    };
    for (const auto &[a, b, c] : result.m_triangles) {
        add(a, b);
        add(b, c);
        add(c, a);
    }
    // El borde del polígono, recorrido al revés, cancela lo que queda.
    const auto count = static_cast<std::uint32_t>(points.size());
    for (std::uint32_t i = 0; i < count; ++i) {
        add((i + 1) % count, i);
    }
    for (const auto &[ends, sum] : balance) {
        EXPECT_EQ(sum, 0) << "arista " << ends.first << "–" << ends.second;
    }
}

// Además, ningún triángulo encima de otro ni al revés: todos giran como el polígono, y sus áreas
// suman la suya. Devuelve cuántos no tienen área.
std::ptrdiff_t expect_fills(const polygon &points, const triangulation &result) {
    expect_covers_every_edge(points, result);
    const float whole = signed_area(points);
    float total = 0.0F;
    const std::vector<float> areas = areas_of(points, result);
    for (const float area : areas) {
        EXPECT_GE(area * whole, 0.0F);
        total += area;
    }
    EXPECT_NEAR(total, whole, 1e-5F * std::max(1.0F, std::fabs(whole)));
    return std::ranges::count_if(areas,
                                 [](float area) { return mz::core::exactly_equal(area, 0.0F); });
}

TEST(TriangulatePolygonTest, ATriangleIsItself) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {2.0F, 0.0F}, {0.0F, 2.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

TEST(TriangulatePolygonTest, ASquareGivesTwoTriangles) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {2.0F, 0.0F}, {2.0F, 2.0F}, {0.0F, 2.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// Una punta de flecha. La esquina 0 es convexa, pero su triángulo tiene adentro la 2, la cóncava:
// cortarla taparía el hueco de la flecha.
TEST(TriangulatePolygonTest, AConcavePolygonIsNotCutAcrossItsNotch) {
    slicing_memory memory;
    const polygon points{{0.0F, 4.0F}, {-3.0F, -2.0F}, {0.0F, 0.0F}, {3.0F, -2.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// Un contorno invertido gira en sentido horario, y sus triángulos también: así cierran con la
// piel, que lo recorre igual.
TEST(TriangulatePolygonTest, AClockwisePolygonGivesClockwiseTriangles) {
    slicing_memory memory;
    const polygon points{{3.0F, -2.0F}, {0.0F, 0.0F}, {-3.0F, -2.0F}, {0.0F, 4.0F}};
    ASSERT_LT(signed_area(points), 0.0F);
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// El punto 2 está en mitad del lado 1–3. La primera esquina que se prueba, la 0, lo tiene sobre
// el borde de su triángulo: si eso no contara, cortarla dejaría 1, 2 y 3, alineados y sin área.
TEST(TriangulatePolygonTest, APointOnTheDiagonalBlocksTheEar) {
    slicing_memory memory;
    const polygon points{{4.0F, 0.0F}, {2.0F, 4.0F}, {1.0F, 2.0F}, {0.0F, 0.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// La tapa del cubo cortado al medio: las 4 esquinas y el punto de la mitad de cada lado, que sale
// de la diagonal de la cara.
TEST(TriangulatePolygonTest, PointsInTheMiddleOfEachSideAreUsed) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {1.0F, 0.0F}, {2.0F, 0.0F}, {2.0F, 1.0F},
                         {2.0F, 2.0F}, {1.0F, 2.0F}, {0.0F, 2.0F}, {0.0F, 1.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// Dos puntos en el mismo lugar necesitan un triángulo sin área: el que une la arista entre ellos
// con el resto. Uno solo: los demás llenan el cuadrado como si el punto no estuviera repetido.
TEST(TriangulatePolygonTest, ARepeatedPointCostsOneTriangleWithoutArea) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {0.0F, 0.0F}, {2.0F, 0.0F}, {2.0F, 2.0F}, {0.0F, 2.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 1);
}

// Dos lóbulos unidos en un punto, por el que el contorno pasa dos veces (el 0 y el 3). Pasa cuando
// el plano corta una dona justo donde se separan dos contornos. El triángulo de la esquina 0 no
// tiene ningún punto adentro, pero cruza de un lóbulo al otro, por encima del hueco: lo delatan
// las aristas que salen del 3, que entran en él.
//
//              0,3
//         1  ╱╱   ╲╲  5
//          ╲ ╱     ╲ ╱
//           2       4
TEST(TriangulatePolygonTest, TwoLobesThatTouchAtAPointAreNotJoined) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {-4.0F, -1.0F}, {-1.0F, -4.0F},
                         {0.0F, 0.0F}, {1.0F, -4.0F},  {4.0F, -1.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    // Un triángulo por lóbulo, y dos sin área entre los puntos repetidos.
    EXPECT_EQ(expect_fills(points, result), 2);
}

// Un anillo que se cierra en un punto: sus dos puntas, la 0 y la 5, se tocan. El hueco del medio
// es el triángulo 5, 6, 7. Al revés que en los dos lóbulos, cada punta queda afuera del ángulo de
// la otra y no impide cortarla. Y tiene que ser así: las otras esquinas tienen el hueco adentro de
// su triángulo, así que las puntas son las únicas orejas.
//
//       1 ╲         ╱ 4
//       │   ╲ 0,5 ╱   │
//       │     ╱ ╲     │
//       │   7 ─── 6   │
//       2 ─────────── 3
TEST(TriangulatePolygonTest, TwoTipsThatTouchAreStillEars) {
    slicing_memory memory;
    const polygon points{{0.0F, 2.0F}, {-3.0F, 3.0F}, {-3.0F, -3.0F}, {3.0F, -3.0F},
                         {3.0F, 3.0F}, {0.0F, 2.0F},  {2.0F, 0.0F},   {-2.0F, 0.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// Lo mismo en un marco de 1 m de ancho, con una punta que llega desde la izquierda (la 0) y la otra
// desde arriba (la 6). En el anillo de arriba, la otra punta queda afuera por el lado anterior de
// la esquina; aquí, por el siguiente.
TEST(TriangulatePolygonTest, ATipThatTouchesFromTheOtherSideIsStillAnEar) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {-6.0F, 2.0F}, {-6.0F, -6.0F}, {6.0F, -6.0F},
                         {6.0F, 6.0F}, {-5.0F, 6.0F}, {0.0F, 0.0F},   {1.0F, 5.0F},
                         {5.0F, 5.0F}, {5.0F, -5.0F}, {-5.0F, -5.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    EXPECT_EQ(result.m_forced_ears, 0U);
}

// El plano roza una esquina de la malla: todos los puntos en el mismo lugar. No hay ninguna
// oreja, y las aristas quedan cubiertas igual.
TEST(TriangulatePolygonTest, APolygonInOnePlaceIsForcedAndStaysClosed) {
    slicing_memory memory;
    const polygon points(5, vec2{0.3F, 0.7F});
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 3);
    // El último triángulo es lo que queda, no una oreja.
    EXPECT_EQ(result.m_forced_ears, 2U);
}

// El plano roza una arista: el contorno va por ella y vuelve.
TEST(TriangulatePolygonTest, APolygonOnALineIsForcedAndStaysClosed) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {1.0F, 0.0F}, {3.0F, 0.0F}, {2.0F, 0.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 2);
    EXPECT_EQ(result.m_forced_ears, 1U);
}

// Una púa: de 0 sube hasta 1 y vuelve por la misma línea, pero solo hasta 2. No hay ninguna oreja,
// y la esquina que se fuerza es la más plana, la 1, que no tiene área. Forzar la primera, la 0,
// taparía 31 veces el área del polígono.
//
//                  1
//                  │
//                  2
//                ╱ │
//       4 ───── 3 ─ 0
TEST(TriangulatePolygonTest, TheForcedEarIsTheFlattestCorner) {
    slicing_memory memory;
    const polygon points{{4.0F, 0.0F}, {4.0F, 4.0F}, {4.0F, 1.0F}, {3.0F, 0.0F}, {0.0F, 0.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 2);
    EXPECT_EQ(result.m_forced_ears, 1U);
}

// Un polígono que se cruza no tiene una triangulación correcta. Lo que se pide es que las aristas
// queden cubiertas y que las áreas sumen la suya, con signo.
TEST(TriangulatePolygonTest, APolygonThatCrossesItselfStaysClosed) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {4.0F, 0.0F}, {0.0F, 3.0F}, {4.0F, 3.0F}, {2.0F, 5.0F}};
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    expect_covers_every_edge(points, result);
    float total = 0.0F;
    for (const float area : areas_of(points, result)) {
        total += area;
    }
    EXPECT_NEAR(total, signed_area(points), 1e-5F);
}

// Después de cada corte se sigue desde más adelante. Volver siempre al comienzo cortaría un
// abanico: todos los triángulos desde el mismo punto, cada vez más finos.
TEST(TriangulatePolygonTest, TheEarsGoAroundThePolygon) {
    slicing_memory memory;
    polygon points;
    constexpr std::size_t count = 16;
    for (std::size_t i = 0; i < count; ++i) {
        const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / count;
        points.emplace_back(std::cos(angle), std::sin(angle));
    }
    const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

    EXPECT_EQ(expect_fills(points, result), 0);
    std::array<int, count> uses{};
    for (const auto &triangle : result.m_triangles) {
        for (const std::uint32_t corner : triangle) {
            ++uses[corner];
        }
    }
    // En un abanico, el punto común está en los 14.
    EXPECT_LE(std::ranges::max(uses), 7);
}

// Polígonos con forma de estrella: cada punto a una distancia al azar del centro, en ángulos que
// crecen. Son simples, casi siempre cóncavos, y su área se conoce.
TEST(TriangulatePolygonProperty, ARandomSimplePolygonIsFilled) {
    mz::test::property_rng rng;
    slicing_memory memory;
    for (int i = 0; i < 400; ++i) {
        memory.m_out.reset();
        polygon points;
        const std::uint32_t count = 3 + rng.next_u32() % 60;
        for (std::uint32_t k = 0; k < count; ++k) {
            const float angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(k) /
                                static_cast<float>(count);
            points.push_back(vec2{std::cos(angle), std::sin(angle)} * rng.next_float(0.3F, 1.0F));
        }
        // La mitad, en sentido horario.
        if (i % 2 == 1) {
            std::ranges::reverse(points);
        }
        const triangulation result = triangulate_polygon(points, memory.m_out, memory.m_scratch);

        expect_fills(points, result);
        EXPECT_EQ(result.m_forced_ears, 0U);
        if (HasFailure()) {
            return;
        }
    }
}

TEST(TriangulatePolygonDeathTest, TwoPointsAreNotAPolygon) {
    slicing_memory memory;
    const polygon points{{0.0F, 0.0F}, {1.0F, 0.0F}};
    EXPECT_DEATH((void)triangulate_polygon(points, memory.m_out, memory.m_scratch),
                 "un polígono de 2 puntos");
}

} // namespace
