#include "mz/cooker/slicing.h"

#include "mz/cooker/manifold.h"
#include "mz/core/assert.h"
#include "mz/core/vec.h"

#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <cstddef>
#include <format>
#include <limits>
#include <numeric>
#include <utility>

namespace mz::cooker {
namespace {

// Una posición como tres enteros, los bits de sus floats, y el vértice de donde salió. El
// orden no significa nada geométrico: solo deja juntas las posiciones iguales. Los enteros
// siempre se pueden ordenar, y los floats no: con un NaN, < no es un orden y std::sort tiene
// comportamiento indefinido.
struct position_key {
    std::array<std::uint32_t, 3> m_bits;
    std::uint32_t m_vertex;

    // Compara m_bits y, si son iguales, m_vertex. Nunca hay dos claves iguales, así que hay un
    // solo orden posible, y el resultado no depende de cómo ordene std::sort.
    std::strong_ordering operator<=>(const position_key &) const = default;
};

std::array<std::uint32_t, 3> bits_of(core::vec3 position) {
    return {std::bit_cast<std::uint32_t>(position.m_x), std::bit_cast<std::uint32_t>(position.m_y),
            std::bit_cast<std::uint32_t>(position.m_z)};
}

// Conjuntos disjuntos (union-find): cada conjunto es un árbol, y su raíz lo representa. Unir
// dos conjuntos es colgar una raíz de la otra, así que las partes conexas salen de una sola
// pasada por los triángulos, sin armar antes una lista de vecinos.
class disjoint_sets {
public:
    // Al principio, cada elemento es su propio conjunto.
    explicit disjoint_sets(std::size_t count) : m_parents(count) {
        std::iota(m_parents.begin(), m_parents.end(), 0U);
    }

    // La raíz del conjunto. De paso acorta el camino: cada elemento que visita pasa a colgar
    // de su abuelo (path halving), y así las búsquedas siguientes son casi directas.
    std::uint32_t find(std::uint32_t element) {
        while (m_parents[element] != element) {
            m_parents[element] = m_parents[m_parents[element]];
            element = m_parents[element];
        }
        return element;
    }

    void unite(std::uint32_t a, std::uint32_t b) { m_parents[find(b)] = find(a); }

private:
    std::vector<std::uint32_t> m_parents;
};

// Cuántos vértices no aparecen en ningún triángulo.
std::size_t count_unused(std::size_t vertex_count, std::span<const std::uint32_t> indices) {
    std::vector<bool> used(vertex_count, false);
    for (const std::uint32_t vertex : indices) {
        used[vertex] = true;
    }
    return static_cast<std::size_t>(std::ranges::count(used, false));
}

} // namespace

std::vector<std::uint32_t> weld_positions(std::span<const core::mesh_vertex> vertices) {
    std::vector<position_key> keys;
    keys.reserve(vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        keys.push_back(
            {.m_bits = bits_of(vertices[i].m_position), .m_vertex = static_cast<std::uint32_t>(i)});
    }
    std::ranges::sort(keys);

    // Cada grupo de posiciones iguales quedó junto y ordenado por vértice: el primero del
    // grupo es el de menor índice, y todos apuntan a él.
    std::vector<std::uint32_t> weld(vertices.size());
    std::size_t first = 0;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (keys[i].m_bits != keys[first].m_bits) {
            first = i;
        }
        weld[keys[i].m_vertex] = keys[first].m_vertex;
    }
    return weld;
}

mesh_shells find_shells(std::span<const std::uint32_t> indices,
                        std::span<const std::uint32_t> weld) {
    MZ_CHECK(indices.size() % 3 == 0, "{} índices no son triángulos", indices.size());
    disjoint_sets sets(weld.size());
    for (std::size_t t = 0; t < indices.size(); t += 3) {
        const std::uint32_t a = weld[indices[t]];
        sets.unite(a, weld[indices[t + 1]]);
        sets.unite(a, weld[indices[t + 2]]);
    }

    // Recién ahora se numeran, en otra pasada: qué vértice quedó como representante depende de
    // en qué orden se unieron, y el número de la cáscara no.
    constexpr std::uint32_t unnumbered = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> numbers(weld.size(), unnumbered);
    mesh_shells shells{.m_vertex_shells = numbers, .m_count = 0};
    for (const std::uint32_t vertex : indices) {
        std::uint32_t &number = numbers[sets.find(weld[vertex])];
        if (number == unnumbered) {
            number = shells.m_count++;
        }
        shells.m_vertex_shells[vertex] = number;
    }
    const auto missing = std::ranges::find(shells.m_vertex_shells, unnumbered);
    MZ_CHECK(missing == shells.m_vertex_shells.end(), "el vértice {} no está en ningún triángulo",
             missing - shells.m_vertex_shells.begin());
    return shells;
}

core::result<slicing_data, cook_error>
make_slicing_data(std::span<const core::mesh_vertex> vertices,
                  std::span<const std::uint32_t> indices) {
    // Primero el límite, que es solo una comparación: una malla enorme no llega a ordenarse.
    if (vertices.size() > core::mesh_max_sliced_vertices) {
        return core::unexpected{cook_error{.m_kind = cook_error_kind::too_many_vertices,
                                           .m_object = {},
                                           .m_detail = std::format("tiene {}", vertices.size())}};
    }
    // Cada chequeo supone que los anteriores pasaron, así que el orden importa.
    if (auto checked = check_positions(vertices); !checked) {
        return core::unexpected{std::move(checked).error()};
    }
    if (const std::size_t unused = count_unused(vertices.size(), indices); unused > 0) {
        return core::unexpected{cook_error{.m_kind = cook_error_kind::unused_vertex,
                                           .m_object = {},
                                           .m_detail = std::format("hay {}", unused)}};
    }

    if (auto checked = check_triangles(vertices, indices); !checked) {
        return core::unexpected{std::move(checked).error()};
    }

    slicing_data data{.m_weld = weld_positions(vertices), .m_shells = {}};
    data.m_shells = find_shells(indices, data.m_weld);
    if (auto checked = check_edges(vertices, indices, data.m_weld, data.m_shells); !checked) {
        return core::unexpected{std::move(checked).error()};
    }
    if (auto checked = check_shell_orientation(vertices, indices, data.m_shells); !checked) {
        return core::unexpected{std::move(checked).error()};
    }
    return data;
}

} // namespace mz::cooker
