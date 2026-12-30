#include "mz/slicing/split.h"

#include "crossing.h"
#include "edge_table.h"

#include "mz/core/assert.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"

#include <cstddef>
#include <cstdint>

namespace mz::slicing {

namespace {

// La normal entre otras dos, de largo 1. Si las dos son casi opuestas, la interpolada queda casi
// sin largo y su dirección es puro redondeo: se usa `low`. El umbral es sobre el largo al
// cuadrado (un largo de 0.0001) y solo decide cómo se ilumina el vértice, no la topología.
core::vec3 interpolate_normal(core::vec3 low, core::vec3 high, float t) {
    MZ_TRACE_ONLY();
    constexpr float min_length_squared = 1e-8F;
    const core::vec3 normal = lerp(low, high, t);
    return length_squared(normal) > min_length_squared ? normalize(normal) : low;
}

} // namespace

split_mesh split_triangles(const sliceable_mesh &mesh, const signed_distances &distances,
                           const mesh_section &section, core::arena &out,
                           core::scratch_arenas &scratch) {
    MZ_ZONE();
    // Sin costuras y con la malla cerrada, un vértice por segmento; en el peor caso, cada
    // triángulo tiene los dos suyos.
    const std::size_t max_vertices = 2 * section.m_segments.size();
    split_mesh result{.m_vertices = {out, max_vertices, "vértices nuevos"},
                      .m_triangles = {out, 3 * section.m_segments.size(), "triángulos partidos"}};

    const core::scratch_scope temp = scratch.begin(out);
    edge_table numbers{temp.memory(), max_vertices};

    // El índice del vértice nuevo en la arista entre dos vértices de la malla, que se crea la
    // primera vez que se pide. La posición es la del punto de corte: aquí no se vuelve a
    // calcular.
    const auto vertex_on = [&](std::uint32_t a, std::uint32_t b, std::uint32_t point_number) {
        const cut_point &point = section.m_points[point_number];
        // El t del punto se mide desde m_low. Se ordena por el vértice soldado y no por el
        // índice, porque las copias de una costura pueden venir en otro orden.
        const bool a_is_low = mesh.m_weld[a] == point.m_low;
        const std::uint32_t low = a_is_low ? a : b;
        const std::uint32_t high = a_is_low ? b : a;
        const auto fresh = static_cast<std::uint32_t>(result.m_vertices.size());
        const std::uint32_t number = numbers.find_or_insert(low, high, fresh);
        if (number == fresh) {
            const core::mesh_vertex &from = mesh.m_vertices[low];
            const core::mesh_vertex &to = mesh.m_vertices[high];
            result.m_vertices.push_back(
                {.m_vertex = {.m_position = point.m_position,
                              .m_normal = interpolate_normal(from.m_normal, to.m_normal, point.m_t),
                              .m_uv = lerp(from.m_uv, to.m_uv, point.m_t)},
                 .m_point = point_number});
        }
        return static_cast<std::uint32_t>(mesh.m_vertices.size()) + number;
    };

    for (const cut_segment &segment : section.m_segments) {
        const std::size_t first_index = std::size_t{3} * segment.m_triangle;
        const auto crossed =
            find_crossing(mesh.m_indices.subspan(first_index).first<3>(), distances);
        MZ_CHECK(crossed.has_value(),
                 "el triángulo {} está en la sección, pero con estas distancias no cruza el plano",
                 segment.m_triangle);
        const auto [lone, next, previous, lone_side] = *crossed;

        const bool lone_is_positive = lone_side == plane_side::positive;
        const std::uint32_t leaving =
            vertex_on(lone, next, lone_is_positive ? segment.m_from : segment.m_to);
        const std::uint32_t returning =
            vertex_on(previous, lone, lone_is_positive ? segment.m_to : segment.m_from);

        const plane_side other_side =
            lone_is_positive ? plane_side::negative : plane_side::positive;
        result.m_triangles.push_back({.m_indices = {lone, leaving, returning},
                                      .m_source = segment.m_triangle,
                                      .m_side = lone_side});
        result.m_triangles.push_back({.m_indices = {leaving, next, previous},
                                      .m_source = segment.m_triangle,
                                      .m_side = other_side});
        result.m_triangles.push_back({.m_indices = {leaving, previous, returning},
                                      .m_source = segment.m_triangle,
                                      .m_side = other_side});
    }
    return result;
}

} // namespace mz::slicing
