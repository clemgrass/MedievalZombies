#pragma once

// Mallas de los tests del cocinador, armadas en el código con sus números a la vista: no hace
// falta pasar por un glTF para probar funciones que reciben vértices e índices.

#include "mz/cooker/mesh.h"
#include "mz/core/mesh_format.h"
#include "mz/core/vec.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <utility>

namespace mz::test {

inline core::mesh_vertex at(core::vec3 position) {
    return {.m_position = position, .m_normal = {0.0F, 1.0F, 0.0F}, .m_uv = {0.0F, 0.0F}};
}

// Suma a la malla un cubo de 2 m con 24 vértices, 4 por cara, como lo exporta glTF: cada
// esquina se repite en sus 3 caras, una vez por normal. Cada cara es una normal n y dos ejes
// (u, v) con u × v = n, y sus esquinas son center + n ± u ± v. Con centros enteros las
// posiciones son exactas, así que dos cubos que se tocan comparten las mismas.
inline void append_cube(cooker::mesh_data &mesh, core::vec3 center) {
    struct face {
        core::vec3 m_n;
        core::vec3 m_u;
        core::vec3 m_v;
    };
    constexpr std::array faces{
        face{.m_n = {1.0F, 0.0F, 0.0F}, .m_u = {0.0F, 0.0F, -1.0F}, .m_v = {0.0F, 1.0F, 0.0F}},
        face{.m_n = {-1.0F, 0.0F, 0.0F}, .m_u = {0.0F, 0.0F, 1.0F}, .m_v = {0.0F, 1.0F, 0.0F}},
        face{.m_n = {0.0F, 1.0F, 0.0F}, .m_u = {1.0F, 0.0F, 0.0F}, .m_v = {0.0F, 0.0F, -1.0F}},
        face{.m_n = {0.0F, -1.0F, 0.0F}, .m_u = {1.0F, 0.0F, 0.0F}, .m_v = {0.0F, 0.0F, 1.0F}},
        face{.m_n = {0.0F, 0.0F, 1.0F}, .m_u = {1.0F, 0.0F, 0.0F}, .m_v = {0.0F, 1.0F, 0.0F}},
        face{.m_n = {0.0F, 0.0F, -1.0F}, .m_u = {-1.0F, 0.0F, 0.0F}, .m_v = {0.0F, 1.0F, 0.0F}},
    };
    for (const face &f : faces) {
        const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
        for (const core::vec3 corner : {f.m_n - f.m_u - f.m_v, f.m_n + f.m_u - f.m_v,
                                        f.m_n + f.m_u + f.m_v, f.m_n - f.m_u + f.m_v}) {
            mesh.m_vertices.push_back(
                {.m_position = center + corner, .m_normal = f.m_n, .m_uv = {0.0F, 0.0F}});
        }
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            mesh.m_indices.push_back(first + corner);
        }
    }
}

inline cooker::mesh_data cubes(std::span<const core::vec3> centers) {
    cooker::mesh_data mesh;
    for (const core::vec3 center : centers) {
        append_cube(mesh, center);
    }
    return mesh;
}

inline cooker::mesh_data cube() { return cubes(std::array{core::vec3{0.0F, 0.0F, 0.0F}}); }

// Quita la última cara: sus 4 vértices y sus 2 triángulos. En un cubo es la de −Z.
inline void remove_last_face(cooker::mesh_data &mesh) {
    mesh.m_vertices.resize(mesh.m_vertices.size() - 4);
    mesh.m_indices.resize(mesh.m_indices.size() - 6);
}

// Da vuelta los triángulos desde `first` hasta el final: cada uno se recorre al revés, y su
// primer vértice no cambia.
inline void flip_triangles_from(cooker::mesh_data &mesh, std::size_t first) {
    for (std::size_t t = 3 * first; t < mesh.m_indices.size(); t += 3) {
        std::swap(mesh.m_indices[t + 1], mesh.m_indices[t + 2]);
    }
}

} // namespace mz::test
