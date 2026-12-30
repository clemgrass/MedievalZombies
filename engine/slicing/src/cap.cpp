#include "mz/slicing/cap.h"

#include "mz/core/zone.h"
#include "mz/slicing/triangulate.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mz::slicing {

plane_basis make_plane_basis(core::vec3 normal) {
    // El eje del mundo más lejos de la normal: su componente más chica. Así el producto cruz
    // nunca queda cerca de 0, que al normalizarlo sería puro redondeo.
    const float x = std::fabs(normal.m_x);
    const float y = std::fabs(normal.m_y);
    const float z = std::fabs(normal.m_z);
    core::vec3 axis{0.0F, 0.0F, 1.0F};
    if (x <= y && x <= z) {
        axis = {1.0F, 0.0F, 0.0F};
    } else if (y <= z) {
        axis = {0.0F, 1.0F, 0.0F};
    }
    const core::vec3 u = normalize(cross(axis, normal));
    // u × (n × u) = n · (u · u) − u · (u · n) = n, porque u mide 1 y es perpendicular a n.
    return {.m_u = u, .m_v = cross(normal, u)};
}

section_caps cap_contours(const core::plane &cut, const mesh_section &section,
                          const section_contours &contours, core::arena &out,
                          core::scratch_arenas &scratch) {
    MZ_ZONE();
    const std::size_t points = section.m_points.size();
    // Un contorno de n puntos da n − 2 triángulos por lado.
    const std::size_t triangles = contours.m_segments.size() - 2 * contours.m_contours.size();
    section_caps caps{.m_vertices = {out, 2 * points, "vértices de las tapas"},
                      .m_triangles = {out, 2 * triangles, "triángulos de las tapas"},
                      .m_forced_ears = 0};

    const plane_basis basis = make_plane_basis(cut.normal());
    // Hacia afuera: lo que queda del lado positivo termina en el plano, y afuera es contra la
    // normal.
    for (const core::vec3 outward : {-cut.normal(), cut.normal()}) {
        for (const cut_point &point : section.m_points) {
            caps.m_vertices.push_back({.m_position = point.m_position,
                                       .m_normal = outward,
                                       .m_uv = basis.project(point.m_position)});
        }
    }

    const auto negative = static_cast<std::uint32_t>(points);
    for (std::size_t number = 0; number < contours.m_contours.size(); ++number) {
        const contour &loop = contours.m_contours[number];
        // Una lámina sin espesor (los mismos tres vértices, en los dos sentidos) da un contorno que
        // va y vuelve entre 2 puntos. No hay nada que tapar: sus dos aristas se cierran entre sí.
        if (loop.m_count < 3) {
            continue;
        }
        const auto segments = contours.m_segments.span().subspan(loop.m_first, loop.m_count);

        // Se libera en cada vuelta: la memoria de trabajo es la del contorno más grande, y no la
        // de todos.
        const core::scratch_scope temp = scratch.begin(out);
        core::fixed_vector<core::vec2> polygon{temp.memory(), segments.size(), "contorno en 2D"};
        for (const cut_segment &segment : segments) {
            polygon.push_back(caps.m_vertices[segment.m_from].m_uv);
        }
        const triangulation filled = triangulate_polygon(polygon.span(), temp.memory(), scratch);
        caps.m_forced_ears += filled.m_forced_ears;

        const auto contour_number = static_cast<std::uint32_t>(number);
        for (const auto &corners : filled.m_triangles) {
            const std::uint32_t a = segments[corners[0]].m_from;
            const std::uint32_t b = segments[corners[1]].m_from;
            const std::uint32_t c = segments[corners[2]].m_from;
            // Un contorno exterior es antihorario visto desde la normal: tal cual, mira hacia
            // ella, que es el afuera del lado negativo. El positivo lo lleva al revés.
            caps.m_triangles.push_back({.m_indices = {a, c, b},
                                        .m_contour = contour_number,
                                        .m_side = plane_side::positive});
            caps.m_triangles.push_back({.m_indices = {negative + a, negative + b, negative + c},
                                        .m_contour = contour_number,
                                        .m_side = plane_side::negative});
        }
    }
    return caps;
}

} // namespace mz::slicing
