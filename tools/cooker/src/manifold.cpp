#include "mz/cooker/manifold.h"

#include "mz/cooker/mesh.h"
#include "mz/core/assert.h"
#include "mz/core/scalar.h"
#include "mz/core/vec.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <cstddef>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace mz::cooker {
namespace {

check_result fail(cook_error_kind kind, std::string detail) {
    return core::unexpected{
        cook_error{.m_kind = kind, .m_object = {}, .m_detail = std::move(detail)}};
}

// La posición como se busca en Blender. Con todos sus decimales: dos vértices que casi se tocan
// se verían iguales si se redondeara.
std::string in_blender(core::vec3 position) {
    const core::vec3 p = engine_to_blender(position);
    return std::format("({}, {}, {})", p.m_x, p.m_y, p.m_z);
}

bool is_finite(core::vec3 v) {
    return std::isfinite(v.m_x) && std::isfinite(v.m_y) && std::isfinite(v.m_z);
}

void require_triangles(std::span<const std::uint32_t> indices) {
    MZ_CHECK(indices.size() % 3 == 0, "{} índices no son triángulos", indices.size());
}

// Un vector en double, para que las cuentas con posiciones casi no redondeen.
using double3 = std::array<double, 3>;

// De a hacia b. La resta de dos floats en double es exacta, salvo que uno sea cientos de
// millones de veces más grande que el otro (2²⁹): un float tiene 24 bits, y un double, 53.
double3 from_to(core::vec3 a, core::vec3 b) {
    return {static_cast<double>(b.m_x) - static_cast<double>(a.m_x),
            static_cast<double>(b.m_y) - static_cast<double>(a.m_y),
            static_cast<double>(b.m_z) - static_cast<double>(a.m_z)};
}

// Si u × v es cero: cada componente es la resta de dos productos, y es cero si son iguales. Se
// comparan sin restarlos. Dos productos iguales redondean al mismo double, así que un triángulo
// alineado siempre se ve.
bool is_cross_zero(const double3 &u, const double3 &v) {
    return core::exactly_equal(u[1] * v[2], u[2] * v[1]) &&
           core::exactly_equal(u[2] * v[0], u[0] * v[2]) &&
           core::exactly_equal(u[0] * v[1], u[1] * v[0]);
}

// a · (b × c): seis veces el volumen con signo del tetraedro que forman con el origen.
double triple_product(const double3 &a, const double3 &b, const double3 &c) {
    return (a[0] * (b[1] * c[2] - b[2] * c[1])) + (a[1] * (b[2] * c[0] - b[0] * c[2])) +
           (a[2] * (b[0] * c[1] - b[1] * c[0]));
}

// Una arista de un triángulo, entre dos vértices soldados, y en qué sentido la recorre.
struct triangle_edge {
    std::uint32_t m_low;
    std::uint32_t m_high;
    bool m_ascending; // de m_low a m_high

    // Ordenarlas deja juntas las de los mismos dos vértices. Dos claves iguales son
    // indistinguibles, así que el resultado no depende de cómo ordene std::sort.
    std::strong_ordering operator<=>(const triangle_edge &) const = default;
};

std::vector<triangle_edge> sorted_edges(std::span<const std::uint32_t> indices,
                                        std::span<const std::uint32_t> weld) {
    std::vector<triangle_edge> edges;
    edges.reserve(indices.size());
    for (std::size_t t = 0; t < indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t from = weld[indices[t + k]];
            const std::uint32_t to = weld[indices[t + ((k + 1) % 3)]];
            MZ_CHECK(from != to, "el triángulo {} repite el vértice soldado {}", t / 3, from);
            edges.push_back({.m_low = std::min(from, to),
                             .m_high = std::max(from, to),
                             .m_ascending = from < to});
        }
    }
    std::ranges::sort(edges);
    return edges;
}

// Las aristas con un mismo defecto: cuántas hay, y la primera con sus triángulos.
struct edge_defects {
    std::size_t m_count = 0;
    triangle_edge m_first{};
    std::size_t m_first_triangles = 0;

    void add(const triangle_edge &edge, std::size_t triangles) {
        if (m_count == 0) {
            m_first = edge;
            m_first_triangles = triangles;
        }
        ++m_count;
    }
};

} // namespace

check_result check_positions(std::span<const core::mesh_vertex> vertices) {
    std::size_t count = 0;
    std::size_t first = 0;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        if (!is_finite(vertices[i].m_position)) {
            first = count == 0 ? i : first;
            ++count;
        }
    }
    if (count == 0) {
        return std::monostate{};
    }
    return fail(cook_error_kind::non_finite_position,
                std::format("hay {}; la primera, la del vértice {} del glTF, es {} en los ejes de "
                            "Blender",
                            count, first, in_blender(vertices[first].m_position)));
}

check_result check_triangles(std::span<const core::mesh_vertex> vertices,
                             std::span<const std::uint32_t> indices) {
    require_triangles(indices);
    const auto position = [&](std::size_t corner) { return vertices[indices[corner]].m_position; };

    std::size_t count = 0;
    std::size_t first = 0;
    for (std::size_t t = 0; t < indices.size(); t += 3) {
        const core::vec3 a = position(t);
        if (is_cross_zero(from_to(a, position(t + 1)), from_to(a, position(t + 2)))) {
            first = count == 0 ? t : first;
            ++count;
        }
    }
    if (count == 0) {
        return std::monostate{};
    }
    return fail(cook_error_kind::degenerate_triangle,
                std::format("hay {}; el primero tiene sus vértices en {}, {} y {} en los ejes de "
                            "Blender",
                            count, in_blender(position(first)), in_blender(position(first + 1)),
                            in_blender(position(first + 2))));
}

check_result check_edges(std::span<const core::mesh_vertex> vertices,
                         std::span<const std::uint32_t> indices,
                         std::span<const std::uint32_t> weld, const mesh_shells &shells) {
    require_triangles(indices);
    const std::vector<triangle_edge> edges = sorted_edges(indices, weld);

    edge_defects crowded;
    edge_defects same_way;
    edge_defects open;
    for (std::size_t begin = 0; begin < edges.size();) {
        // Cada grupo son los triángulos de una arista: van juntos, los descendentes primero.
        const triangle_edge &edge = edges[begin];
        std::size_t end = begin + 1;
        while (end < edges.size() && edges[end].m_low == edge.m_low &&
               edges[end].m_high == edge.m_high) {
            ++end;
        }
        const std::size_t triangles = end - begin;
        if (triangles > 2) {
            crowded.add(edge, triangles);
        } else if (triangles == 1) {
            open.add(edge, triangles);
        } else if (edge.m_ascending == edges[begin + 1].m_ascending) {
            same_way.add(edge, triangles);
        }
        begin = end;
    }

    const auto where = [&](const edge_defects &defects) {
        return std::format("en la cáscara {}, va de {} a {} en los ejes de Blender",
                           shells.m_vertex_shells[defects.m_first.m_low],
                           in_blender(vertices[defects.m_first.m_low].m_position),
                           in_blender(vertices[defects.m_first.m_high].m_position));
    };
    if (crowded.m_count > 0) {
        return fail(cook_error_kind::non_manifold_edge,
                    std::format("hay {}; la primera, con {} triángulos, {}", crowded.m_count,
                                crowded.m_first_triangles, where(crowded)));
    }
    if (same_way.m_count > 0) {
        return fail(cook_error_kind::inconsistent_winding,
                    std::format("hay {}; la primera, {}", same_way.m_count, where(same_way)));
    }
    if (open.m_count > 0) {
        return fail(cook_error_kind::open_edge,
                    std::format("hay {}; la primera, {}", open.m_count, where(open)));
    }
    return std::monostate{};
}

check_result check_shell_orientation(std::span<const core::mesh_vertex> vertices,
                                     std::span<const std::uint32_t> indices,
                                     const mesh_shells &shells) {
    require_triangles(indices);
    // Cada triángulo forma un tetraedro con un punto fijo, y la suma de sus volúmenes con signo
    // es el de la cáscara (el teorema de la divergencia). El punto puede ser cualquiera: con un
    // vértice de la misma cáscara, las cuentas quedan chicas aunque la pieza esté lejos del origen.
    constexpr std::uint32_t unset = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> anchors(shells.m_count, unset);
    std::vector<double> volumes(shells.m_count, 0.0);
    for (std::size_t t = 0; t < indices.size(); t += 3) {
        const std::uint32_t shell = shells.m_vertex_shells[indices[t]];
        if (anchors[shell] == unset) {
            anchors[shell] = indices[t];
        }
        const core::vec3 anchor = vertices[anchors[shell]].m_position;
        volumes[shell] += triple_product(from_to(anchor, vertices[indices[t]].m_position),
                                         from_to(anchor, vertices[indices[t + 1]].m_position),
                                         from_to(anchor, vertices[indices[t + 2]].m_position));
    }

    const auto is_inverted = [](double volume) { return volume <= 0.0; };
    const auto first = std::ranges::find_if(volumes, is_inverted);
    if (first == volumes.end()) {
        return std::monostate{};
    }
    const auto shell = static_cast<std::size_t>(first - volumes.begin());
    return fail(cook_error_kind::inverted_shell,
                std::format("hay {}; la primera es la cáscara {}, que pasa por {} en los ejes de "
                            "Blender",
                            std::ranges::count_if(volumes, is_inverted), shell,
                            in_blender(vertices[anchors[shell]].m_position)));
}

} // namespace mz::cooker
