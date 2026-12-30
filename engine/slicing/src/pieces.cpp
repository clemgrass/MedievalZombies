#include "mz/slicing/pieces.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

namespace mz::slicing {

namespace {

constexpr std::uint32_t unassigned = std::numeric_limits<std::uint32_t>::max();

// Un vector lleno de copias de `value`, para escribirlo después en cualquier orden.
template <typename T>
core::fixed_vector<T> filled(core::arena &memory, std::size_t count, const T &value,
                             std::string_view name) {
    core::fixed_vector<T> result{memory, count, name};
    while (!result.full()) {
        result.push_back(value);
    }
    return result;
}

// Conjuntos disjuntos (union-find): cada conjunto es un árbol, y su raíz lo representa. Unir dos es
// colgar una raíz de la otra, así que alcanza con una pasada por los triángulos, sin armar antes
// una lista de vecinos.
class disjoint_sets {
public:
    // Al principio, cada elemento es su propio conjunto.
    disjoint_sets(core::arena &memory, std::size_t count)
        : m_parents(memory, count, "vértices unidos") {
        while (!m_parents.full()) {
            m_parents.push_back(static_cast<std::uint32_t>(m_parents.size()));
        }
    }

    // La raíz del conjunto. De paso acorta el camino: cada elemento que visita pasa a colgar de su
    // abuelo (path halving), y las búsquedas siguientes son casi directas.
    std::uint32_t find(std::uint32_t element) {
        MZ_TRACE_ONLY();
        while (m_parents[element] != element) {
            m_parents[element] = m_parents[m_parents[element]];
            element = m_parents[element];
        }
        return element;
    }

    void unite(std::uint32_t a, std::uint32_t b) {
        MZ_TRACE_ONLY();
        m_parents[find(b)] = find(a);
    }

private:
    core::fixed_vector<std::uint32_t> m_parents;
};

// Los triángulos de un corte, repartidos entre los pedazos.
//
// Un vértice propio puede salir de tres lugares: un original del borde, uno nuevo de la piel o uno
// de la tapa. Se numeran en una sola lista, y cada número es una "fuente":
//
//     0 … n − 1                   los originales
//     n + 2k, n + 2k + 1          el nuevo k, en el lado negativo y en el positivo
//     después de los nuevos       los de la tapa, que ya son uno por lado
//
// Así cada fuente es de un solo pedazo, y para no repetir vértices basta recordar qué lugar tiene
// en él.
class sorter {
public:
    sorter(const sliceable_mesh &mesh, const signed_distances &distances,
           const mesh_section &section, const section_caps &caps, const split_mesh &split,
           core::arena &temp)
        : m_mesh(mesh), m_distances(distances), m_section(section), m_caps(caps), m_split(split),
          m_piece_of(filled(temp, mesh.m_vertices.size(), unassigned, "pedazo de cada vértice")),
          m_places(filled(temp, first_cap_source() + caps.m_vertices.size(), unassigned,
                          "lugar de cada fuente")),
          m_pieces(temp, number_pieces(temp), "cuentas de los pedazos") {
        while (!m_pieces.full()) {
            m_pieces.push_back({});
        }
        count();
    }

    // La mayor cantidad de vértices propios de un pedazo.
    [[nodiscard]] std::uint32_t most_vertices() const {
        return std::ranges::max(m_pieces, {}, &piece::m_vertex_count).m_vertex_count;
    }

    // Reserva cada lista con su tamaño exacto y la llena.
    [[nodiscard]] mesh_pieces write(core::arena &out) {
        // El tramo de cada pedazo empieza donde termina el del anterior.
        piece end;
        for (piece &one : m_pieces) {
            one.m_first_model_index = end.m_first_model_index;
            one.m_first_vertex = end.m_first_vertex;
            one.m_first_index = end.m_first_index;
            end.m_first_model_index += one.m_model_index_count;
            end.m_first_vertex += one.m_vertex_count;
            end.m_first_index += one.m_skin_index_count + one.m_cap_index_count;
        }

        constexpr std::uint16_t no_index = 0;
        mesh_pieces result{
            .m_pieces = {out, m_pieces.size(), "pedazos"},
            .m_model_indices = filled(out, end.m_first_model_index, no_index, "índices al modelo"),
            .m_vertices = filled(out, end.m_first_vertex, core::mesh_vertex{}, "vértices propios"),
            .m_origins = filled(out, end.m_first_vertex, unassigned, "orígenes de los vértices"),
            .m_indices = filled(out, end.m_first_index, no_index, "índices propios")};
        for (const piece &one : m_pieces) {
            result.m_pieces.push_back(one);
        }
        write_vertices(result);
        write_indices(result);
        return result;
    }

private:
    [[nodiscard]] plane_side side(std::uint32_t vertex) const {
        return side_of(m_distances.m_values[vertex]);
    }

    [[nodiscard]] bool is_crossed(std::span<const std::uint32_t, 3> triangle) const {
        return side(triangle[0]) != side(triangle[1]) || side(triangle[1]) != side(triangle[2]);
    }

    // Llena m_piece_of y devuelve cuántos pedazos hay.
    std::size_t number_pieces(core::arena &temp) {
        MZ_ZONE();
        const std::span<const std::uint32_t> weld = m_mesh.m_weld;
        disjoint_sets sets{temp, weld.size()};
        for (std::size_t i = 0; i < m_mesh.m_indices.size(); ++i) {
            // La arista que sale de este vértice, dentro de su triángulo.
            const std::uint32_t from = m_mesh.m_indices[i];
            const std::uint32_t to = m_mesh.m_indices[i % 3 == 2 ? i - 2 : i + 1];
            if (side(from) == side(to)) {
                sets.unite(weld[from], weld[to]);
            }
        }

        // Recién ahora se numeran, en otra pasada: qué vértice quedó de raíz depende de en qué
        // orden se unieron, y el número del pedazo no. El de una raíz es el de todo su conjunto.
        std::uint32_t count = 0;
        for (const std::uint32_t vertex : m_mesh.m_indices) {
            std::uint32_t &number = m_piece_of[sets.find(weld[vertex])];
            if (number == unassigned) {
                number = count++;
            }
            m_piece_of[weld[vertex]] = number;
        }
        return count;
    }

    [[nodiscard]] std::uint32_t piece_of_vertex(std::uint32_t vertex) const {
        return m_piece_of[m_mesh.m_weld[vertex]];
    }

    // Un punto de corte está en dos pedazos: el del extremo positivo de su arista y el del
    // negativo.
    [[nodiscard]] std::uint32_t piece_of_point(std::uint32_t number, plane_side on) const {
        const cut_point &point = m_section.m_points[number];
        return m_piece_of[side(point.m_low) == on ? point.m_low : point.m_high];
    }

    [[nodiscard]] std::size_t first_split_source() const { return m_mesh.m_vertices.size(); }
    [[nodiscard]] std::size_t first_cap_source() const {
        return first_split_source() + 2 * m_split.m_vertices.size();
    }

    [[nodiscard]] std::size_t skin_source(std::uint32_t index, plane_side on) const {
        const std::size_t originals = m_mesh.m_vertices.size();
        if (index < originals) {
            return index;
        }
        return first_split_source() + 2 * (index - originals) +
               (on == plane_side::positive ? 1 : 0);
    }

    // Recorre los triángulos que se dibujan con vértices propios, en el orden en que van en cada
    // pedazo: primero la piel y después la tapa. A `visit` le llegan el pedazo, las tres fuentes y
    // si es de la tapa.
    void for_each_own_triangle(
        std::invocable<std::uint32_t, const std::array<std::size_t, 3> &, bool> auto visit) const {
        for (const split_triangle &triangle : m_split.m_triangles) {
            const auto [a, b, c] = triangle.m_indices;
            // Las tres partes de un triángulo cruzado tienen al menos un vértice original.
            const std::uint32_t original = std::min({a, b, c});
            visit(piece_of_vertex(original),
                  std::array{skin_source(a, triangle.m_side), skin_source(b, triangle.m_side),
                             skin_source(c, triangle.m_side)},
                  false);
        }
        const std::size_t points = m_section.m_points.size();
        for (const cap_triangle &triangle : m_caps.m_triangles) {
            const auto [a, b, c] = triangle.m_indices;
            const auto point = static_cast<std::uint32_t>(a % points);
            const std::size_t first = first_cap_source();
            visit(piece_of_point(point, triangle.m_side),
                  std::array{first + a, first + b, first + c}, true);
        }
    }

    // Cuenta lo de cada pedazo y le da su lugar a cada vértice propio, en el orden en que aparece.
    void count() {
        MZ_ZONE();
        for (std::size_t i = 0; i < m_mesh.m_indices.size(); i += 3) {
            const auto triangle = m_mesh.m_indices.subspan(i).first<3>();
            for (const std::uint32_t vertex : triangle) {
                m_pieces[piece_of_vertex(vertex)].m_side = side(vertex);
            }
            if (!is_crossed(triangle)) {
                m_pieces[piece_of_vertex(triangle[0])].m_model_index_count += 3;
            }
        }
        for_each_own_triangle(
            [this](std::uint32_t number, const std::array<std::size_t, 3> &sources, bool is_cap) {
                piece &one = m_pieces[number];
                (is_cap ? one.m_cap_index_count : one.m_skin_index_count) += 3;
                for (const std::size_t source : sources) {
                    if (m_places[source] == unassigned) {
                        m_places[source] = one.m_vertex_count++;
                    }
                }
            });
    }

    void write_vertices(mesh_pieces &result) const {
        MZ_ZONE();
        const auto write = [&](std::size_t source, std::uint32_t number,
                               const core::mesh_vertex &vertex, std::size_t origin) {
            // Un original lejos del corte, o un punto que ninguna tapa usa.
            if (m_places[source] == unassigned) {
                return;
            }
            const std::size_t place = m_pieces[number].m_first_vertex + m_places[source];
            result.m_vertices[place] = vertex;
            result.m_origins[place] = static_cast<std::uint32_t>(origin);
        };

        const std::size_t originals = m_mesh.m_vertices.size();
        for (std::uint32_t vertex = 0; vertex < originals; ++vertex) {
            write(vertex, piece_of_vertex(vertex), m_mesh.m_vertices[vertex],
                  m_mesh.m_weld[vertex]);
        }
        std::size_t source = first_split_source();
        for (const cut_vertex &fresh : m_split.m_vertices) {
            for (const plane_side on : {plane_side::negative, plane_side::positive}) {
                write(source++, piece_of_point(fresh.m_point, on), fresh.m_vertex,
                      originals + fresh.m_point);
            }
        }
        // En la tapa van primero todos los puntos del lado positivo.
        const std::size_t points = m_section.m_points.size();
        for (std::size_t i = 0; i < m_caps.m_vertices.size(); ++i) {
            const auto point = static_cast<std::uint32_t>(i % points);
            const plane_side on = i < points ? plane_side::positive : plane_side::negative;
            write(source++, piece_of_point(point, on), m_caps.m_vertices[i], originals + point);
        }
    }

    // Cada pedazo va llenando sus tramos: el comienzo de cada uno, que ya está copiado en el
    // resultado, avanza y pasa a ser el lugar del próximo índice.
    void write_indices(mesh_pieces &result) {
        MZ_ZONE();
        for (std::size_t i = 0; i < m_mesh.m_indices.size(); i += 3) {
            const auto triangle = m_mesh.m_indices.subspan(i).first<3>();
            if (is_crossed(triangle)) {
                continue;
            }
            piece &one = m_pieces[piece_of_vertex(triangle[0])];
            for (const std::uint32_t vertex : triangle) {
                result.m_model_indices[one.m_first_model_index++] =
                    static_cast<std::uint16_t>(vertex);
            }
        }
        // La piel de un pedazo ya está entera cuando llega su primera tapa.
        for_each_own_triangle(
            [&](std::uint32_t number, const std::array<std::size_t, 3> &sources, bool /*is_cap*/) {
                for (const std::size_t source : sources) {
                    result.m_indices[m_pieces[number].m_first_index++] =
                        static_cast<std::uint16_t>(m_places[source]);
                }
            });
    }

    const sliceable_mesh &m_mesh;
    const signed_distances &m_distances;
    const mesh_section &m_section;
    const section_caps &m_caps;
    const split_mesh &m_split;
    // Por vértice soldado.
    core::fixed_vector<std::uint32_t> m_piece_of;
    // El lugar de cada fuente entre los vértices propios de su pedazo.
    core::fixed_vector<std::uint32_t> m_places;
    core::fixed_vector<piece> m_pieces;
};

} // namespace

core::result<mesh_pieces, oversized_piece>
build_pieces(const sliceable_mesh &mesh, const signed_distances &distances,
             const mesh_section &section, const section_caps &caps, const split_mesh &split,
             core::arena &out, core::scratch_arenas &scratch) {
    MZ_ZONE();
    MZ_CHECK(mesh.m_vertices.size() <= core::mesh_max_sliced_vertices,
             "una malla de {} vértices no cabe en índices de 16 bits", mesh.m_vertices.size());
    if (section.m_segments.empty()) {
        return mesh_pieces{.m_pieces = {out, 0, "pedazos"},
                           .m_model_indices = {out, 0, "índices al modelo"},
                           .m_vertices = {out, 0, "vértices propios"},
                           .m_origins = {out, 0, "orígenes de los vértices"},
                           .m_indices = {out, 0, "índices propios"}};
    }

    const core::scratch_scope temp = scratch.begin(out);
    sorter pieces{mesh, distances, section, caps, split, temp.memory()};
    // Antes de pedirle nada a `out`: así, con un error, no queda nada a medio escribir.
    if (pieces.most_vertices() > piece_max_vertices) {
        return core::unexpected{oversized_piece{.m_vertices = pieces.most_vertices()}};
    }
    return pieces.write(out);
}

} // namespace mz::slicing
