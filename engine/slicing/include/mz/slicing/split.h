#pragma once

// El tercer paso del corte: partir los triángulos que cruza el plano.
//
// Un triángulo cruzado da siempre tres. El vértice que quedó solo de su lado se queda con un
// triángulo; del otro lado queda un cuadrilátero, que se parte en dos por una diagonal:
//
//              lone
//              ╱  ╲
//        P ───╱────╲─── Q         (lone, P, Q)
//            ╱      ╲             (P, next, previous)
//         next ── previous        (P, previous, Q)
//
// Los tres giran igual que el original. La diagonal queda dentro del triángulo, así que elegir
// siempre la misma no afecta a los vecinos.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/mesh_format.h"
#include "mz/core/scratch.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/mesh.h"
#include "mz/slicing/section.h"

#include <array>
#include <cstdint>

namespace mz::slicing {

// Un vértice nuevo, sobre una arista cortada. En una costura, la misma arista soldada son dos
// aristas de la malla con otra normal u otra UV: su punto de corte es uno solo, y tiene un
// vértice nuevo por cada una. Los dos quedan en la misma posición, bit a bit.
struct cut_vertex {
    core::mesh_vertex m_vertex;
    // El punto de corte donde está.
    std::uint32_t m_point = 0;
};

struct split_triangle {
    // Un índice menor que la cantidad de vértices de la malla es un vértice original; desde ahí
    // siguen los nuevos: cantidad + k es el k-ésimo de split_mesh::m_vertices.
    std::array<std::uint32_t, 3> m_indices;
    // El triángulo de la malla del que salió: de él hereda la cáscara y la submalla.
    std::uint32_t m_source;
    plane_side m_side;
};

// Solo lo que cambió. Un triángulo que el plano no cruza no está aquí: queda entero, del lado
// de cualquiera de sus tres vértices.
struct split_mesh {
    core::fixed_vector<cut_vertex> m_vertices;
    // Tres por segmento de la sección, en el mismo orden: primero el del vértice solo, y después
    // los dos del otro lado.
    core::fixed_vector<split_triangle> m_triangles;
};

// Parte el triángulo de cada segmento de la sección. El resultado va en `out`; `scratch` es para
// la tabla que dice si una arista ya tiene su vértice nuevo.
[[nodiscard]] split_mesh split_triangles(const sliceable_mesh &mesh,
                                         const signed_distances &distances,
                                         const mesh_section &section, core::arena &out,
                                         core::scratch_arenas &scratch);

} // namespace mz::slicing
