#pragma once

// La superficie completa de un pedazo, leída solo de lo que devuelve build_pieces(): junta sus dos
// partes y sirve para comprobar que está cerrada y cuánto volumen encierra.

#include "test_meshes.h"

#include "mz/core/vec.h"
#include "mz/slicing/pieces.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace mz::test {

struct surface_corner {
    // El lugar de la superficie: un vértice soldado de la malla o un punto de corte, numerados
    // como en mesh_pieces::m_origins. Es el mismo en las dos partes del pedazo.
    std::uint32_t m_place;
    core::vec3 m_position;
};

using surface_triangle = std::array<surface_corner, 3>;

inline std::vector<surface_triangle>
surface_of(const test_mesh &mesh, const slicing::mesh_pieces &pieces, const slicing::piece &piece) {
    std::vector<surface_triangle> surface;
    const auto model =
        pieces.m_model_indices.span().subspan(piece.m_first_model_index, piece.m_model_index_count);
    for (std::size_t i = 0; i < model.size(); i += 3) {
        surface_triangle triangle{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const std::uint16_t vertex = model[i + corner];
            triangle[corner] = {.m_place = mesh.m_weld[vertex],
                                .m_position = mesh.m_vertices[vertex].m_position};
        }
        surface.push_back(triangle);
    }
    const auto own = pieces.m_indices.span().subspan(
        piece.m_first_index, piece.m_skin_index_count + piece.m_cap_index_count);
    for (std::size_t i = 0; i < own.size(); i += 3) {
        surface_triangle triangle{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const std::size_t vertex = std::size_t{piece.m_first_vertex} + own[i + corner];
            triangle[corner] = {.m_place = pieces.m_origins[vertex],
                                .m_position = pieces.m_vertices[vertex].m_position};
        }
        surface.push_back(triangle);
    }
    return surface;
}

// Si cada arista está en dos triángulos, uno en cada sentido: la superficie es cerrada, manifold y
// bien orientada.
inline bool is_closed(const std::vector<surface_triangle> &surface) {
    std::vector<std::pair<std::uint32_t, std::uint32_t>> edges;
    for (const auto &[a, b, c] : surface) {
        edges.insert(edges.end(),
                     {{a.m_place, b.m_place}, {b.m_place, c.m_place}, {c.m_place, a.m_place}});
    }
    std::ranges::sort(edges);
    return std::ranges::adjacent_find(edges) == edges.end() &&
           std::ranges::all_of(edges, [&edges](const auto &edge) {
               return std::ranges::binary_search(edges, std::pair{edge.second, edge.first});
           });
}

// El volumen, sumando con signo los tetraedros que forma cada triángulo con el origen (el teorema
// de la divergencia). Negativo si los triángulos miran hacia adentro.
inline float volume_of(const std::vector<surface_triangle> &surface) {
    float volume = 0.0F;
    for (const auto &[a, b, c] : surface) {
        volume += dot(a.m_position, cross(b.m_position, c.m_position)) / 6.0F;
    }
    return volume;
}

} // namespace mz::test
