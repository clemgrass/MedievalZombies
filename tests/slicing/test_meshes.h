#pragma once

// Las mallas de los tests del corte, armadas en el código como si ya estuvieran cocinadas, y la
// memoria que piden sus funciones.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/mesh_format.h"
#include "mz/core/region.h"
#include "mz/core/scalar.h"
#include "mz/core/scratch.h"
#include "mz/core/vec.h"
#include "mz/slicing/mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string_view>
#include <utility>
#include <vector>

namespace mz::test {

struct test_mesh {
    std::vector<core::mesh_vertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    // Los dos los llena cook().
    std::vector<std::uint32_t> m_weld;
    std::vector<std::uint32_t> m_shells;

    [[nodiscard]] slicing::sliceable_mesh view() const {
        return {.m_vertices = m_vertices,
                .m_indices = m_indices,
                .m_weld = m_weld,
                .m_shells = m_shells};
    }
};

inline bool same_position(core::vec3 a, core::vec3 b) {
    return core::exactly_equal(a.m_x, b.m_x) && core::exactly_equal(a.m_y, b.m_y) &&
           core::exactly_equal(a.m_z, b.m_z);
}

// Lo que agrega el cocinador, el índice soldado y las cáscaras, de la forma más lenta y a la
// vista, para no depender de él. Hay que volver a llamarla si cambian los vértices o los
// triángulos.
inline void cook(test_mesh &mesh) {
    // Soldar: comparar todos contra todos.
    mesh.m_weld.clear();
    for (const core::mesh_vertex &vertex : mesh.m_vertices) {
        std::uint32_t first = 0;
        while (!same_position(mesh.m_vertices[first].m_position, vertex.m_position)) {
            ++first;
        }
        mesh.m_weld.push_back(first);
    }

    // Las cáscaras: cada triángulo les pasa a sus tres vértices soldados el menor de sus números,
    // hasta que ninguno cambia. Los que quedan con el mismo son una cáscara.
    std::vector<std::uint32_t> lowest = mesh.m_weld;
    for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t i = 0; i < mesh.m_indices.size(); i += 3) {
            const std::array corners{mesh.m_weld[mesh.m_indices[i]],
                                     mesh.m_weld[mesh.m_indices[i + 1]],
                                     mesh.m_weld[mesh.m_indices[i + 2]]};
            const std::uint32_t least =
                std::min({lowest[corners[0]], lowest[corners[1]], lowest[corners[2]]});
            for (const std::uint32_t corner : corners) {
                changed = changed || lowest[corner] != least;
                lowest[corner] = least;
            }
        }
    }
    // Numeradas desde 0, en el orden de los triángulos.
    mesh.m_shells.assign(mesh.m_vertices.size(), 0);
    std::vector<std::uint32_t> found;
    for (const std::uint32_t index : mesh.m_indices) {
        const std::uint32_t shell = lowest[mesh.m_weld[index]];
        const auto place = std::ranges::find(found, shell);
        mesh.m_shells[index] = static_cast<std::uint32_t>(place - found.begin());
        if (place == found.end()) {
            found.push_back(shell);
        }
    }
}

inline core::mesh_vertex at(core::vec3 position) {
    return {.m_position = position, .m_normal = {0.0F, 1.0F, 0.0F}, .m_uv = {0.0F, 0.0F}};
}

// Un solo triángulo, abierto. El corte no necesita que la malla sea cerrada hasta que encadena
// los contornos.
inline test_mesh triangle(core::vec3 a, core::vec3 b, core::vec3 c) {
    test_mesh mesh{
        .m_vertices = {at(a), at(b), at(c)}, .m_indices = {0, 1, 2}, .m_weld = {}, .m_shells = {}};
    cook(mesh);
    return mesh;
}

// Las dos mallas en una, con `second` corrida por `offset`. Los triángulos de `first` van antes.
inline test_mesh joined(const test_mesh &first, const test_mesh &second, core::vec3 offset) {
    test_mesh mesh = first;
    const auto added = static_cast<std::uint32_t>(first.m_vertices.size());
    for (core::mesh_vertex vertex : second.m_vertices) {
        vertex.m_position = vertex.m_position + offset;
        mesh.m_vertices.push_back(vertex);
    }
    for (const std::uint32_t index : second.m_indices) {
        mesh.m_indices.push_back(added + index);
    }
    cook(mesh);
    return mesh;
}

// Un cubo de 2 m centrado en el origen, con 24 vértices, 4 por cara: cada esquina está 3 veces,
// una por normal, como lo exporta glTF. Cada cara es una normal n y dos ejes (u, v) con
// u × v = n, y sus esquinas son n ± u ± v.
inline test_mesh cube() {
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
    test_mesh mesh;
    for (const face &f : faces) {
        const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
        mesh.m_vertices.push_back(
            {.m_position = f.m_n - f.m_u - f.m_v, .m_normal = f.m_n, .m_uv = {0.0F, 1.0F}});
        mesh.m_vertices.push_back(
            {.m_position = f.m_n + f.m_u - f.m_v, .m_normal = f.m_n, .m_uv = {1.0F, 1.0F}});
        mesh.m_vertices.push_back(
            {.m_position = f.m_n + f.m_u + f.m_v, .m_normal = f.m_n, .m_uv = {1.0F, 0.0F}});
        mesh.m_vertices.push_back(
            {.m_position = f.m_n - f.m_u + f.m_v, .m_normal = f.m_n, .m_uv = {0.0F, 0.0F}});
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            mesh.m_indices.push_back(first + corner);
        }
    }
    cook(mesh);
    return mesh;
}

// La superficie de un grupo de cubos de 1 m, cada uno en la celda que dicen sus tres números: el
// de {0, 0, 0} va de 0 a 1 en cada eje. Las caras entre dos cubos vecinos no están, así que es una
// sola cáscara. Dos cubos que se tocan solo por una arista no sirven: en esa arista habría cuatro
// caras.
inline test_mesh blocks(const std::vector<std::array<int, 3>> &cells) {
    const test_mesh unit = cube();
    test_mesh mesh;
    for (const auto &[x, y, z] : cells) {
        for (std::size_t face = 0; face < 6; ++face) {
            const core::vec3 normal = unit.m_vertices[4 * face].m_normal;
            const std::array neighbor{x + static_cast<int>(normal.m_x),
                                      y + static_cast<int>(normal.m_y),
                                      z + static_cast<int>(normal.m_z)};
            if (std::ranges::find(cells, neighbor) != cells.end()) {
                continue;
            }
            const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
            const core::vec3 center{static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F,
                                    static_cast<float>(z) + 0.5F};
            for (std::size_t corner = 0; corner < 4; ++corner) {
                core::mesh_vertex vertex = unit.m_vertices[4 * face + corner];
                vertex.m_position = center + vertex.m_position * 0.5F;
                mesh.m_vertices.push_back(vertex);
            }
            for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
                mesh.m_indices.push_back(first + corner);
            }
        }
    }
    cook(mesh);
    return mesh;
}

// Una "U" de 3 m de ancho: una base de 1 m de alto y dos patas que llegan hasta los 3 m.
inline test_mesh letter_u() {
    return blocks({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0, 1, 0}, {0, 2, 0}, {2, 1, 0}, {2, 2, 0}});
}

// Una dona acostada en el plano XZ: cerrada, curva y no convexa, así que un plano la puede
// cortar en dos contornos. La primera y la última fila de vértices están en el mismo lugar con
// otra UV, una costura de textura en cada sentido.
inline test_mesh torus(std::uint32_t around, std::uint32_t across) {
    constexpr float major_radius = 1.0F;
    constexpr float minor_radius = 0.4F;
    constexpr float full_turn = 2.0F * std::numbers::pi_v<float>;

    test_mesh mesh;
    for (std::uint32_t i = 0; i <= around; ++i) {
        for (std::uint32_t j = 0; j <= across; ++j) {
            // El módulo hace que la última fila repita los ángulos de la primera, y con ellos
            // las posiciones, bit a bit.
            const float a = full_turn * static_cast<float>(i % around) / static_cast<float>(around);
            const float b = full_turn * static_cast<float>(j % across) / static_cast<float>(across);
            const core::vec3 outward{std::cos(a), 0.0F, -std::sin(a)};
            const core::vec3 normal =
                outward * std::cos(b) + core::vec3{0.0F, 1.0F, 0.0F} * std::sin(b);
            mesh.m_vertices.push_back(
                {.m_position = outward * major_radius + normal * minor_radius,
                 .m_normal = normal,
                 .m_uv = {static_cast<float>(i) / static_cast<float>(around),
                          static_cast<float>(j) / static_cast<float>(across)}});
        }
    }
    const std::uint32_t row = across + 1;
    for (std::uint32_t i = 0; i < around; ++i) {
        for (std::uint32_t j = 0; j < across; ++j) {
            const std::uint32_t corner = i * row + j;
            for (const std::uint32_t index :
                 {corner, corner + row, corner + row + 1, corner, corner + row + 1, corner + 1}) {
                mesh.m_indices.push_back(index);
            }
        }
    }
    cook(mesh);
    return mesh;
}

// Láminas de dos caras que comparten vértices: 512 abajo y `above` arriba, hasta 170, y cada par de
// uno de arriba y uno de abajo es una arista que el plano y = 0 cruza. El vértice i de arriba usa
// los de abajo de a pares, j con j ^ (3i + 1): cada i arma pares distintos, así que ninguna arista
// se repite y la malla es cerrada. Como esos números usan los 9 bits de j, los pares unen todo lo
// de abajo en un solo pedazo, enorme para una malla de pocos vértices: 512 × (above + 1) propios.
inline test_mesh fan_of_sheets(std::uint32_t above) {
    constexpr std::uint32_t below = 512;
    test_mesh mesh;
    for (std::uint32_t j = 0; j < below; ++j) {
        mesh.m_vertices.push_back(at({static_cast<float>(j), -1.0F, 0.0F}));
    }
    for (std::uint32_t i = 0; i < above; ++i) {
        mesh.m_vertices.push_back(at({static_cast<float>(i), 1.0F, 1.0F}));
        for (std::uint32_t j = 0; j < below; ++j) {
            const std::uint32_t pair = j ^ (3 * i + 1);
            // Los dos sentidos del par dan las dos caras.
            mesh.m_indices.insert(mesh.m_indices.end(), {below + i, j, pair});
        }
    }
    cook(mesh);
    return mesh;
}

// La arena donde el corte deja su resultado y las scratch para sus temporales.
struct slicing_memory {
    // `bytes` es el tamaño de cada una de las tres.
    explicit slicing_memory(std::size_t bytes = std::size_t{1} << 20U)
        : m_out(make("salida del corte", bytes)),
          m_scratch(make("scratch 1", bytes), make("scratch 2", bytes)) {}

    core::arena m_out;
    core::scratch_arenas m_scratch;

private:
    static core::region make(std::string_view name, std::size_t bytes) {
        auto created = core::region::create(name, bytes);
        MZ_CHECK(created.has_value(), "el test no pudo crear la región \"{}\"", name);
        return std::move(created).value();
    }
};

} // namespace mz::test
