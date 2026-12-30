#include "mz/slicing/classify.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <cstddef>
#include <cstdint>

namespace mz::slicing {

signed_distances classify_vertices(const sliceable_mesh &mesh, const core::plane &plane,
                                   core::arena &out) {
    MZ_ZONE();
    MZ_ASSERT(mesh.m_weld.size() == mesh.m_vertices.size(),
              "el índice soldado tiene {} entradas, y la malla, {} vértices", mesh.m_weld.size(),
              mesh.m_vertices.size());

    signed_distances distances{.m_values = {out, mesh.m_vertices.size(), "distancias al plano"}};
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        const std::uint32_t welded = mesh.m_weld[vertex];
        MZ_ASSERT(welded <= vertex, "el vértice {} apunta al {}, que viene después", vertex,
                  welded);
        // El vértice soldado viene antes que sus copias, así que su distancia ya está.
        distances.m_values.push_back(
            welded == vertex ? core::signed_distance(plane, mesh.m_vertices[vertex].m_position)
                             : distances.m_values[welded]);
    }
    return distances;
}

} // namespace mz::slicing
