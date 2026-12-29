#include "mz/slicing/contours.h"

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/core/result.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/section.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace {

using mz::core::plane;
using mz::core::vec3;
using mz::slicing::chain_contours;
using mz::slicing::contour;
using mz::slicing::cut_point;
using mz::slicing::cut_segment;
using mz::slicing::mesh_section;
using mz::slicing::open_contour;
using mz::slicing::section_contours;
using mz::test::same_position;
using mz::test::slicing_memory;
using mz::test::test_mesh;

constexpr vec3 up{0.0F, 1.0F, 0.0F};

using chain_result = mz::core::result<section_contours, open_contour>;

struct chained {
    mesh_section m_section;
    chain_result m_result;
};

chained chain(const test_mesh &mesh, const plane &cut, slicing_memory &memory) {
    const auto distances = mz::slicing::classify_vertices(mesh.view(), cut, memory.m_out);
    mesh_section section =
        mz::slicing::find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    chain_result result = chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch);
    return {.m_section = std::move(section), .m_result = std::move(result)};
}

// Cada segmento empieza donde termina el anterior, y el primero, donde termina el último.
void expect_closed(const section_contours &contours, const contour &loop) {
    ASSERT_GT(loop.m_count, 0U);
    ASSERT_LE(loop.m_first + loop.m_count, contours.m_segments.size());
    std::uint32_t end_of_previous = contours.m_segments[loop.m_first + loop.m_count - 1].m_to;
    for (std::uint32_t i = 0; i < loop.m_count; ++i) {
        const cut_segment &segment = contours.m_segments[loop.m_first + i];
        EXPECT_EQ(segment.m_from, end_of_previous);
        end_of_previous = segment.m_to;
    }
}

TEST(ChainContoursTest, APlaneThatMissesTheMeshHasNoContours) {
    slicing_memory memory;
    const chained result = chain(mz::test::cube(), plane{up, 5.0F}, memory);

    ASSERT_TRUE(result.m_result.has_value());
    EXPECT_TRUE(result.m_result.value().m_contours.empty());
    EXPECT_TRUE(result.m_result.value().m_segments.empty());
}

// El cubo cortado al medio, visto desde arriba: 4 puntos en las aristas verticales (las
// esquinas) y 4 en las diagonales de las caras (los medios). Los del medio están alineados con
// las esquinas, y se quedan.
TEST(ChainContoursTest, ACubeCutInHalfHasOneContourOfEightPoints) {
    slicing_memory memory;
    const chained result = chain(mz::test::cube(), plane{up, 0.0F}, memory);

    ASSERT_TRUE(result.m_result.has_value());
    const section_contours &contours = result.m_result.value();
    ASSERT_EQ(contours.m_contours.size(), 1U);
    EXPECT_EQ(contours.m_contours[0].m_first, 0U);
    ASSERT_EQ(contours.m_contours[0].m_count, 8U);
    EXPECT_EQ(contours.m_contours[0].m_shell, 0U);
    expect_closed(contours, contours.m_contours[0]);

    // En orden, cada paso avanza 1 m sobre el borde del cuadrado: si faltara un punto o
    // estuvieran salteados, alguno mediría otra cosa.
    ASSERT_EQ(contours.m_segments.size(), 8U);
    for (const cut_segment &segment : contours.m_segments) {
        const vec3 from = result.m_section.m_points[segment.m_from].m_position;
        const vec3 to = result.m_section.m_points[segment.m_to].m_position;
        EXPECT_FLOAT_EQ(length(to - from), 1.0F);
    }
}

// Dos cubos encimados: sus contornos se cruzan en el plano, pero son de cáscaras distintas y no
// se mezclan.
TEST(ChainContoursTest, TwoShellsGiveTwoContours) {
    slicing_memory memory;
    const test_mesh cubes =
        mz::test::joined(mz::test::cube(), mz::test::cube(), {1.0F, 0.0F, 0.5F});
    const chained result = chain(cubes, plane{up, 0.0F}, memory);

    ASSERT_TRUE(result.m_result.has_value());
    const section_contours &contours = result.m_result.value();
    ASSERT_EQ(contours.m_contours.size(), 2U);
    for (std::uint32_t i = 0; i < 2; ++i) {
        const contour &loop = contours.m_contours[i];
        EXPECT_EQ(loop.m_first, 8 * i);
        EXPECT_EQ(loop.m_count, 8U);
        EXPECT_EQ(loop.m_shell, i);
        expect_closed(contours, loop);
    }
}

// La cáscara es la que cortó el plano, no el número del contorno: aquí solo cruza la segunda.
TEST(ChainContoursTest, AContourKnowsWhichShellItCuts) {
    slicing_memory memory;
    const test_mesh cubes =
        mz::test::joined(mz::test::cube(), mz::test::cube(), {0.0F, 10.0F, 0.0F});
    const chained result = chain(cubes, plane{up, 10.0F}, memory);

    ASSERT_TRUE(result.m_result.has_value());
    ASSERT_EQ(result.m_result.value().m_contours.size(), 1U);
    EXPECT_EQ(result.m_result.value().m_contours[0].m_shell, 1U);
}

// Una dona cortada por un plano horizontal: el borde de afuera y el del agujero, los dos de la
// misma cáscara. Cada uno cruza 20 cuadriláteros, de dos triángulos.
TEST(ChainContoursTest, OneShellCanGiveSeveralContours) {
    slicing_memory memory;
    const chained result = chain(mz::test::torus(20, 10), plane{up, 0.1F}, memory);

    ASSERT_TRUE(result.m_result.has_value());
    const section_contours &contours = result.m_result.value();
    ASSERT_EQ(contours.m_contours.size(), 2U);
    for (const contour &loop : contours.m_contours) {
        EXPECT_EQ(loop.m_count, 40U);
        EXPECT_EQ(loop.m_shell, 0U);
        expect_closed(contours, loop);
    }
}

// El plano toca el cubo solo en la esquina (1, 1, 1), que cuenta como positiva. El contorno le da
// la vuelta con un punto por arista (3 del cubo y una diagonal), y los 4 están en la misma
// posición, bit a bit: por posición no se podrían ordenar.
TEST(ChainContoursTest, APlaneThatTouchesOneVertexGivesAContourWithoutArea) {
    slicing_memory memory;
    const vec3 corner{1.0F, 1.0F, 1.0F};
    const chained result =
        chain(mz::test::cube(), plane::through_point(normalize(corner), corner), memory);

    ASSERT_TRUE(result.m_result.has_value());
    const section_contours &contours = result.m_result.value();
    ASSERT_EQ(contours.m_contours.size(), 1U);
    EXPECT_EQ(contours.m_contours[0].m_count, 4U);
    expect_closed(contours, contours.m_contours[0]);
    for (const cut_point &point : result.m_section.m_points) {
        EXPECT_TRUE(same_position(point.m_position, corner));
    }
}

// El plano x + y = 0 pasa justo por 4 vértices del cubo, y deja solo 2 del lado negativo, en
// x = y = −1. Cruza los 7 triángulos que tocan a esos dos: 2 en cada una de las caras −X, −Y y
// +Z, y 1 en −Z, donde la diagonal no llega a ellos.
TEST(ChainContoursTest, APlaneThroughFourVerticesGivesOneContour) {
    slicing_memory memory;
    const chained result =
        chain(mz::test::cube(), plane{normalize(vec3{1.0F, 1.0F, 0.0F}), 0.0F}, memory);

    ASSERT_TRUE(result.m_result.has_value());
    const section_contours &contours = result.m_result.value();
    ASSERT_EQ(contours.m_contours.size(), 1U);
    EXPECT_EQ(contours.m_contours[0].m_count, 7U);
    expect_closed(contours, contours.m_contours[0]);
    for (const vec3 corner : {vec3{1.0F, -1.0F, 1.0F}, vec3{1.0F, -1.0F, -1.0F},
                              vec3{-1.0F, 1.0F, 1.0F}, vec3{-1.0F, 1.0F, -1.0F}}) {
        EXPECT_TRUE(std::ranges::any_of(result.m_section.m_points, [&](const cut_point &point) {
            return same_position(point.m_position, corner);
        }));
    }
}

// Un triángulo suelto: en uno de sus puntos empieza un segmento y no termina ninguno, y en el
// otro, al revés. Según de qué lado queda el vértice solo, el punto 0 es uno o el otro.
TEST(ChainContoursTest, AnOpenLineIsAnError) {
    slicing_memory memory;
    const test_mesh starts_at_zero =
        mz::test::triangle({0.0F, 1.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});
    const test_mesh ends_at_zero =
        mz::test::triangle({0.0F, -1.0F, 0.0F}, {1.0F, 1.0F, 0.0F}, {-1.0F, 1.0F, 0.0F});
    for (const test_mesh &mesh : {starts_at_zero, ends_at_zero}) {
        const chained result = chain(mesh, plane{up, 0.0F}, memory);
        ASSERT_FALSE(result.m_result.has_value());
        EXPECT_EQ(result.m_result.error().m_point, 0U);
    }
}

// El cubo sin la cara +X, la primera: la línea queda abierta en dos de sus aristas verticales, y
// el error nombra una de ellas.
TEST(ChainContoursTest, AMeshWithAHoleIsAnError) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    mesh.m_indices.erase(mesh.m_indices.begin(), mesh.m_indices.begin() + 6);
    mz::test::cook(mesh);

    const chained result = chain(mesh, plane{up, 0.0F}, memory);

    ASSERT_FALSE(result.m_result.has_value());
    const cut_point &point = result.m_section.m_points[result.m_result.error().m_point];
    EXPECT_FLOAT_EQ(point.m_position.m_x, 1.0F);
}

// Un triángulo de más, pegado a una arista vertical del cubo. Su segmento entra en el contorno
// del cubo desde afuera, con la forma de una ρ:
//
//      ·───▶┌───┐     Quien empiece a caminar por la cola da vueltas en el cuadrado y nunca
//           │   │     vuelve a su comienzo. El triángulo va primero en la malla justamente para
//           └───┘     que el camino empiece por ahí.
TEST(ChainContoursTest, ALineThatJoinsAClosedLoopIsAnErrorAndDoesNotHang) {
    slicing_memory memory;
    const test_mesh fin =
        mz::test::triangle({1.0F, -1.0F, 1.0F}, {1.0F, 1.0F, 1.0F}, {2.0F, 1.0F, 2.0F});
    const test_mesh mesh = mz::test::joined(fin, mz::test::cube(), {});

    const chained result = chain(mesh, plane{up, 0.0F}, memory);

    ASSERT_FALSE(result.m_result.has_value());
    // El punto de la arista con tres triángulos.
    const cut_point &point = result.m_section.m_points[result.m_result.error().m_point];
    EXPECT_TRUE(same_position(point.m_position, {1.0F, 0.0F, 1.0F}));
}

// La sección siempre crece en la arena de salida; los contornos, solo si están bien.
TEST(ChainContoursTest, AnErrorLeavesNothingInTheOutputArena) {
    slicing_memory memory;
    const test_mesh mesh =
        mz::test::triangle({0.0F, 1.0F, 0.0F}, {-1.0F, -1.0F, 0.0F}, {1.0F, -1.0F, 0.0F});
    const auto distances =
        mz::slicing::classify_vertices(mesh.view(), plane{up, 0.0F}, memory.m_out);
    const mesh_section section =
        mz::slicing::find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    const std::size_t used = memory.m_out.used();

    EXPECT_FALSE(chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch).has_value());

    EXPECT_EQ(memory.m_out.used(), used);
    EXPECT_EQ(memory.m_scratch.first().used(), 0U);
}

TEST(ChainContoursDeathTest, TheMeshHasOneShellPerVertex) {
    slicing_memory memory;
    test_mesh mesh = mz::test::cube();
    mesh.m_shells.pop_back();
    EXPECT_DEATH((void)chain(mesh, plane{up, 0.0F}, memory), "23 cáscaras.*24 vértices");
}

} // namespace
