#include "mz/slicing/contours.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace mz::slicing {

namespace {

// Lo que se junta en un punto de corte.
struct joint {
    // Cuántos segmentos empiezan y terminan aquí.
    std::uint32_t m_starts = 0;
    std::uint32_t m_ends = 0;
    // El que empieza aquí, por su número en la sección, o `taken` si ya está en un contorno.
    std::uint32_t m_next = 0;
};

constexpr std::uint32_t taken = std::numeric_limits<std::uint32_t>::max();

} // namespace

core::result<section_contours, open_contour> chain_contours(const sliceable_mesh &mesh,
                                                            const mesh_section &section,
                                                            core::arena &out,
                                                            core::scratch_arenas &scratch) {
    MZ_ZONE();
    MZ_ASSERT(mesh.m_shells.size() == mesh.m_vertices.size(),
              "{} cáscaras para una malla de {} vértices", mesh.m_shells.size(),
              mesh.m_vertices.size());

    const core::scratch_scope temp = scratch.begin(out);
    core::fixed_vector<joint> joints{temp.memory(), section.m_points.size(), "uniones"};
    while (!joints.full()) {
        joints.push_back({});
    }
    for (std::size_t number = 0; number < section.m_segments.size(); ++number) {
        const cut_segment &segment = section.m_segments[number];
        ++joints[segment.m_from].m_starts;
        joints[segment.m_from].m_next = static_cast<std::uint32_t>(number);
        ++joints[segment.m_to].m_ends;
    }

    // Antes de pedirle nada a `out`: así, con un error, no queda nada a medio escribir.
    for (std::size_t point = 0; point < joints.size(); ++point) {
        if (joints[point].m_starts != 1 || joints[point].m_ends != 1) {
            return core::unexpected{open_contour{.m_point = static_cast<std::uint32_t>(point)}};
        }
    }

    // No hay más contornos que segmentos.
    const std::size_t count = section.m_segments.size();
    section_contours contours{.m_segments = {out, count, "segmentos por contorno"},
                              .m_contours = {out, count, "contornos"}};
    for (const cut_segment &first : section.m_segments) {
        std::uint32_t next = joints[first.m_from].m_next;
        if (next == taken) {
            continue;
        }
        contour loop{.m_first = static_cast<std::uint32_t>(contours.m_segments.size()),
                     .m_count = 0,
                     .m_shell = mesh.m_shells[section.m_points[first.m_from].m_low]};
        // Cada vuelta toma un segmento libre, así que todos los contornos juntos dan tantas
        // vueltas como segmentos hay. El primero que aparece ya tomado es el del comienzo.
        while (next != taken) {
            const cut_segment &segment = section.m_segments[next];
            contours.m_segments.push_back(segment);
            ++loop.m_count;
            joints[segment.m_from].m_next = taken;
            next = joints[segment.m_to].m_next;
        }
        contours.m_contours.push_back(loop);
    }
    return contours;
}

} // namespace mz::slicing
