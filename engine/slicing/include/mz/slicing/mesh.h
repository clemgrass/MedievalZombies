#pragma once

// La malla que recibe el corte, tal como la deja el cocinador (mz/core/mesh_format.h). Solo
// apunta a los datos: el corte no cambia la malla original ni la copia.

#include "mz/core/mesh_format.h"

#include <cstdint>
#include <span>

namespace mz::slicing {

struct sliceable_mesh {
    std::span<const core::mesh_vertex> m_vertices;
    // Tres por triángulo, en orden antihorario vistos desde afuera.
    std::span<const std::uint32_t> m_indices;
    // El índice soldado, uno por vértice: el primero que está en su misma posición. Un vértice
    // que apunta a sí mismo es un vértice soldado; los que apuntan a otro son sus copias, las
    // que glTF crea en cada costura de normal o de UV.
    std::span<const std::uint32_t> m_weld;
    // La cáscara de cada vértice. Los tres vértices de un triángulo son de la misma, y también
    // todas las copias de un vértice soldado.
    std::span<const std::uint32_t> m_shells;
};

} // namespace mz::slicing
