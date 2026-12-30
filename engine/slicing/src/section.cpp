#include "mz/slicing/section.h"

#include "crossing.h"
#include "edge_table.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace mz::slicing {

namespace {

std::size_t count_crossed(const sliceable_mesh &mesh, const signed_distances &distances) {
    std::size_t crossed = 0;
    for (std::size_t i = 0; i < mesh.m_indices.size(); i += 3) {
        if (find_crossing(mesh.m_indices.subspan(i).first<3>(), distances).has_value()) {
            ++crossed;
        }
    }
    return crossed;
}

// El punto de corte de la arista entre dos vértices soldados.
cut_point make_cut_point(const sliceable_mesh &mesh, const signed_distances &distances,
                         std::uint32_t low, std::uint32_t high) {
    MZ_TRACE_ONLY();
    const float from_low = distances.m_values[low];
    const float from_high = distances.m_values[high];
    // Las dos distancias tienen lados distintos, así que son floats distintos, y la resta de
    // dos floats distintos nunca da 0 (IEEE 754, por los números subnormales): no hay división
    // por cero. Si un extremo está justo en el plano, t es 0 o 1 exactos, y el punto cae sobre
    // él, bit a bit.
    const float t = from_low / (from_low - from_high);
    return {.m_low = low,
            .m_high = high,
            .m_t = t,
            .m_position =
                lerp(mesh.m_vertices[low].m_position, mesh.m_vertices[high].m_position, t)};
}

} // namespace

mesh_section find_section(const sliceable_mesh &mesh, const signed_distances &distances,
                          core::arena &out, core::scratch_arenas &scratch) {
    MZ_ZONE();
    MZ_ASSERT(distances.m_values.size() == mesh.m_vertices.size(),
              "{} distancias para una malla de {} vértices", distances.m_values.size(),
              mesh.m_vertices.size());
    MZ_ASSERT(mesh.m_indices.size() % 3 == 0, "{} índices no son triángulos enteros",
              mesh.m_indices.size());

    const std::size_t crossed = count_crossed(mesh, distances);
    // En una malla cerrada hay tantos puntos como triángulos cruzados, porque cada punto es de
    // dos. En una abierta, hasta el doble.
    const std::size_t max_points = 2 * crossed;
    mesh_section section{.m_points = {out, max_points, "puntos de corte"},
                         .m_segments = {out, crossed, "segmentos de corte"}};

    const core::scratch_scope temp = scratch.begin(out);
    edge_table numbers{temp.memory(), max_points};

    // El número del punto en la arista entre dos vértices de la malla, que se crea la primera
    // vez que se pide.
    const auto point_on = [&](std::uint32_t a, std::uint32_t b) {
        const auto [low, high] = std::minmax(mesh.m_weld[a], mesh.m_weld[b]);
        const auto fresh = static_cast<std::uint32_t>(section.m_points.size());
        const std::uint32_t number = numbers.find_or_insert(low, high, fresh);
        if (number == fresh) {
            section.m_points.push_back(make_cut_point(mesh, distances, low, high));
        }
        return number;
    };

    for (std::size_t i = 0; i < mesh.m_indices.size(); i += 3) {
        const auto crossed_at = find_crossing(mesh.m_indices.subspan(i).first<3>(), distances);
        if (!crossed_at) {
            continue;
        }
        const std::uint32_t leaving = point_on(crossed_at->m_lone, crossed_at->m_next);
        const std::uint32_t returning = point_on(crossed_at->m_previous, crossed_at->m_lone);
        // Si el vértice solo es positivo, el borde baja al salir de él y sube al volver.
        const bool lone_is_positive = crossed_at->m_lone_side == plane_side::positive;
        section.m_segments.push_back({.m_from = lone_is_positive ? leaving : returning,
                                      .m_to = lone_is_positive ? returning : leaving,
                                      .m_triangle = static_cast<std::uint32_t>(i / 3)});
    }
    return section;
}

} // namespace mz::slicing
