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
    std::vector<std::uint32_t> m_weld;

    [[nodiscard]] slicing::sliceable_mesh view() const {
        return {.m_vertices = m_vertices, .m_indices = m_indices, .m_weld = m_weld};
    }
};

inline bool same_position(core::vec3 a, core::vec3 b) {
    return core::exactly_equal(a.m_x, b.m_x) && core::exactly_equal(a.m_y, b.m_y) &&
           core::exactly_equal(a.m_z, b.m_z);
}

// El índice soldado, comparando todos contra todos: lento y a la vista, para no depender del
// cocinador.
inline void weld(test_mesh &mesh) {
    mesh.m_weld.clear();
    for (const core::mesh_vertex &vertex : mesh.m_vertices) {
        std::uint32_t first = 0;
        while (!same_position(mesh.m_vertices[first].m_position, vertex.m_position)) {
            ++first;
        }
        mesh.m_weld.push_back(first);
    }
}

inline core::mesh_vertex at(core::vec3 position) {
    return {.m_position = position, .m_normal = {0.0F, 1.0F, 0.0F}, .m_uv = {0.0F, 0.0F}};
}

// Un solo triángulo, abierto. El corte no necesita que la malla sea cerrada hasta que encadena
// los contornos.
inline test_mesh triangle(core::vec3 a, core::vec3 b, core::vec3 c) {
    test_mesh mesh{.m_vertices = {at(a), at(b), at(c)}, .m_indices = {0, 1, 2}, .m_weld = {}};
    weld(mesh);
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
    weld(mesh);
    return mesh;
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
    weld(mesh);
    return mesh;
}

// La arena donde el corte deja su resultado y las scratch para sus temporales.
struct slicing_memory {
    slicing_memory()
        : m_out(make("salida del corte")), m_scratch(make("scratch 1"), make("scratch 2")) {}

    core::arena m_out;
    core::scratch_arenas m_scratch;

private:
    static core::region make(std::string_view name) {
        auto created = core::region::create(name, std::size_t{1} << 20U);
        MZ_CHECK(created.has_value(), "el test no pudo crear la región \"{}\"", name);
        return std::move(created).value();
    }
};

} // namespace mz::test
