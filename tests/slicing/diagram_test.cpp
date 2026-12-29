// El ejemplo del diagrama del corte (docs/slicing/diagramas/corte.d2): el cubo de 2 m cortado al
// medio. Muestra los totales de cada paso y sigue al triángulo 0 de punta a punta.

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/section.h"
#include "mz/slicing/split.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace {

using mz::core::vec3;
using mz::slicing::cut_point;
using mz::slicing::cut_segment;
using mz::slicing::plane_side;
using mz::slicing::side_of;
using mz::slicing::split_triangle;

std::string describe(vec3 v) { return std::format("({}, {}, {})", v.m_x, v.m_y, v.m_z); }

TEST(SlicingDiagramTest, WritesTheDiagramExample) {
    mz::test::slicing_memory memory;
    const mz::test::test_mesh mesh = mz::test::cube();
    const mz::core::plane by{{0.0F, 1.0F, 0.0F}, 0.0F};

    const auto distances = mz::slicing::classify_vertices(mesh.view(), by, memory.m_out);
    const auto section =
        mz::slicing::find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    const auto chained =
        mz::slicing::chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch);
    const auto split = mz::slicing::split_triangles(mesh.view(), distances, section, memory.m_out,
                                                    memory.m_scratch);
    ASSERT_FALSE(section.m_segments.empty());
    ASSERT_EQ(section.m_segments[0].m_triangle, 0U);
    ASSERT_TRUE(chained.has_value());
    const auto &contours = chained.value();
    ASSERT_EQ(contours.m_contours.size(), 1U);

    std::size_t welded = 0;
    for (std::size_t vertex = 0; vertex < mesh.m_weld.size(); ++vertex) {
        if (mesh.m_weld[vertex] == vertex) {
            ++welded;
        }
    }
    const auto positive = std::ranges::count_if(
        distances.m_values, [](float d) { return side_of(d) == plane_side::positive; });

    const std::uint32_t a = mesh.m_indices[0];
    const std::uint32_t b = mesh.m_indices[1];
    const std::uint32_t c = mesh.m_indices[2];
    const cut_segment &segment = section.m_segments[0];
    std::string points;
    for (const std::uint32_t number : {segment.m_from, segment.m_to}) {
        const cut_point &point = section.m_points[number];
        points += std::format("\\npunto {}: arista {}–{}, t = {}, en {}", number, point.m_low,
                              point.m_high, point.m_t, describe(point.m_position));
    }
    // La vuelta entera, por los números de sus puntos, hasta volver al primero.
    std::string loop = std::format("{}", contours.m_segments[0].m_from);
    for (const cut_segment &step : contours.m_segments) {
        loop += std::format(" → {}", step.m_to);
    }
    std::string pieces;
    for (std::size_t i = 0; i < 3; ++i) {
        const split_triangle &piece = split.m_triangles[i];
        pieces += std::format("\\n({}, {}, {}), lado {}", piece.m_indices[0], piece.m_indices[1],
                              piece.m_indices[2],
                              piece.m_side == plane_side::positive ? "positivo" : "negativo");
    }

    const std::string example = std::format(
        "# Generado por SlicingDiagramTest.WritesTheDiagramExample\n"
        "# (tests/slicing/diagram_test.cpp). No se edita a mano.\n"
        "example_sliceable_mesh: \"un cubo de 2 m\\n{} vértices, {} soldados\\n{} triángulos\\n"
        "el triángulo 0 es ({}, {}, {})\" {{class: example}}\n"
        "example_plane: \"normal {}, distancia {}:\\nel cubo, cortado al medio\" "
        "{{class: example}}\n"
        "example_signed_distances: \"{} vértices positivos, {} negativos\\n"
        "los del triángulo 0: {}, {}, {}\" {{class: example}}\n"
        "example_mesh_section: \"{} puntos, {} segmentos\\n"
        "el triángulo 0 aporta el segmento {} → {}{}\" {{class: example}}\n"
        "example_section_contours: \"{} contorno de {} segmentos, de la cáscara {}\\n"
        "{}\" {{class: example}}\n"
        "example_split_mesh: \"{} vértices nuevos (del {} al {}), {} triángulos\\n"
        "el triángulo 0 se parte en:{}\" {{class: example}}\n",
        mesh.m_vertices.size(), welded, mesh.m_indices.size() / 3, a, b, c, describe(by.normal()),
        by.distance(), positive, distances.m_values.size() - static_cast<std::size_t>(positive),
        distances.m_values[a], distances.m_values[b], distances.m_values[c],
        section.m_points.size(), section.m_segments.size(), segment.m_from, segment.m_to, points,
        contours.m_contours.size(), contours.m_contours[0].m_count, contours.m_contours[0].m_shell,
        loop, split.m_vertices.size(), mesh.m_vertices.size(),
        mesh.m_vertices.size() + split.m_vertices.size() - 1, split.m_triangles.size(), pieces);

    mz::test::expect_diagram_example("corte.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
