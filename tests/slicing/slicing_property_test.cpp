// Lo que tiene que valer para cualquier plano, sobre mallas cerradas. La mitad de los planos
// pasa justo por un vértice, que es donde un corte suele fallar.

#include "piece_surface.h"
#include "test_meshes.h"

#include "mz/core/asset_format.h"
#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/slicing/cap.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/pieces.h"
#include "mz/slicing/section.h"
#include "mz/slicing/split.h"
#include "mz/test/assets.h"
#include "mz/test/files.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using mz::core::mesh_vertex;
using mz::core::plane;
using mz::core::section_kind;
using mz::core::vec3;
using mz::slicing::build_pieces;
using mz::slicing::cap_contours;
using mz::slicing::cap_triangle;
using mz::slicing::chain_contours;
using mz::slicing::classify_vertices;
using mz::slicing::contour;
using mz::slicing::cut_point;
using mz::slicing::cut_segment;
using mz::slicing::cut_vertex;
using mz::slicing::find_section;
using mz::slicing::mesh_pieces;
using mz::slicing::mesh_section;
using mz::slicing::piece;
using mz::slicing::plane_side;
using mz::slicing::section_caps;
using mz::slicing::section_contours;
using mz::slicing::side_of;
using mz::slicing::signed_distances;
using mz::slicing::split_mesh;
using mz::slicing::split_triangle;
using mz::slicing::split_triangles;
using mz::test::is_closed;
using mz::test::property_rng;
using mz::test::same_position;
using mz::test::section_as;
using mz::test::slicing_memory;
using mz::test::surface_of;
using mz::test::test_mesh;
using mz::test::volume_of;

using edge = std::pair<std::uint32_t, std::uint32_t>;

constexpr int planes_per_mesh = 400;

vec3 random_direction(property_rng &rng) {
    // Un punto al azar dentro de la esfera, sin el centro: así todas las direcciones salen
    // igual de seguido.
    for (;;) {
        const vec3 v{rng.next_float(-1.0F, 1.0F), rng.next_float(-1.0F, 1.0F),
                     rng.next_float(-1.0F, 1.0F)};
        if (length_squared(v) > 0.01F && length_squared(v) < 1.0F) {
            return normalize(v);
        }
    }
}

plane random_plane(property_rng &rng, const test_mesh &mesh, int turn) {
    if (turn % 2 == 0) {
        return {random_direction(rng), rng.next_float(-1.2F, 1.2F)};
    }
    // Por un vértice. Cada cuatro planos, además, paralelo a los ejes: en estas mallas, un plano
    // así contiene aristas y caras enteras.
    const vec3 point = mesh.m_vertices[rng.next_u32() % mesh.m_vertices.size()].m_position;
    constexpr std::array axes{vec3{1.0F, 0.0F, 0.0F}, vec3{0.0F, 1.0F, 0.0F},
                              vec3{0.0F, 0.0F, 1.0F}};
    const vec3 normal = turn % 4 == 1 ? axes[rng.next_u32() % 3] : random_direction(rng);
    return plane::through_point(normal, point);
}

// El poste de M3 (assets/models/training_post.blend), tal como lo lee el juego: dos cáscaras
// convexas, con el índice soldado y las cáscaras del cocinador de verdad, y no los de cook().
test_mesh training_post() {
    const std::vector<std::byte> bytes =
        mz::test::read_file(std::string{MZ_COOKED_MODELS} + "/training_post.mzasset");
    const auto asset = mz::core::read_asset(bytes);
    if (!asset.has_value()) {
        ADD_FAILURE() << "el build no cocinó el poste";
        return {};
    }
    return {.m_vertices = section_as<mesh_vertex>(asset.value(), section_kind::mesh_vertices),
            .m_indices = section_as<std::uint32_t>(asset.value(), section_kind::mesh_indices),
            .m_weld = section_as<std::uint32_t>(asset.value(), section_kind::mesh_weld),
            .m_shells = section_as<std::uint32_t>(asset.value(), section_kind::mesh_shells)};
}

struct slice {
    signed_distances m_distances;
    mesh_section m_section;
    section_contours m_contours;
    section_caps m_caps;
    split_mesh m_split;
};

slice cut(const test_mesh &mesh, const plane &by, slicing_memory &memory) {
    signed_distances distances = classify_vertices(mesh.view(), by, memory.m_out);
    mesh_section section = find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    // Las mallas de este archivo son cerradas: si un contorno queda abierto, value() aborta.
    section_contours contours =
        chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch).value();
    section_caps caps = cap_contours(by, section, contours, memory.m_out, memory.m_scratch);
    split_mesh split =
        split_triangles(mesh.view(), distances, section, memory.m_out, memory.m_scratch);
    return {.m_distances = std::move(distances),
            .m_section = std::move(section),
            .m_contours = std::move(contours),
            .m_caps = std::move(caps),
            .m_split = std::move(split)};
}

// El último paso, aparte: solo lo pagan las propiedades que miran los pedazos. Ocupan `memory`
// hasta la próxima llamada.
mesh_pieces pieces_of(const test_mesh &mesh, const slice &result, slicing_memory &memory) {
    memory.m_out.reset();
    return build_pieces(mesh.view(), result.m_distances, result.m_section, result.m_caps,
                        result.m_split, memory.m_out, memory.m_scratch)
        .value();
}

// Corta cada malla con muchos planos y le pasa cada resultado a `check`.
void for_random_cuts(
    const std::function<void(const test_mesh &, const plane &, const slice &)> &check) {
    property_rng rng;
    slicing_memory memory;
    int cuts = 0;
    int crossed = 0;
    // La última son dos cáscaras encimadas, como las de un personaje.
    for (const test_mesh &mesh :
         {mz::test::cube(), training_post(), mz::test::letter_u(), mz::test::torus(20, 10),
          mz::test::joined(mz::test::cube(), mz::test::torus(12, 6), {0.5F, 0.25F, 0.0F})}) {
        ASSERT_FALSE(mesh.m_indices.empty());
        for (int i = 0; i < planes_per_mesh; ++i) {
            memory.m_out.reset();
            const plane by = random_plane(rng, mesh, i);
            const slice result = cut(mesh, by, memory);
            ++cuts;
            crossed += result.m_section.m_segments.empty() ? 0 : 1;
            check(mesh, by, result);
            if (::testing::Test::HasFailure()) {
                return;
            }
        }
    }
    // Una propiedad sobre cortes que no cortan nada se cumple siempre: la mayoría tiene que
    // cruzar la malla.
    EXPECT_GT(2 * crossed, cuts);
}

vec3 position_of(const test_mesh &mesh, const split_mesh &split, std::uint32_t index) {
    const std::size_t originals = mesh.m_vertices.size();
    return index < originals ? mesh.m_vertices[index].m_position
                             : split.m_vertices[index - originals].m_vertex.m_position;
}

// El doble del área de un triángulo, como vector: apunta hacia donde mira.
vec3 area_vector(vec3 a, vec3 b, vec3 c) { return cross(b - a, c - a); }

// Se mira por índices y no por posición: un vértice nuevo está sobre el plano, y de los dos
// lados a la vez.
TEST(SlicingProperty, EachNewTriangleIsOnOneSide) {
    for_random_cuts([](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        for (const split_triangle &triangle : result.m_split.m_triangles) {
            const auto [a, b, c] = triangle.m_indices;
            EXPECT_TRUE(a != b && b != c && c != a);
            for (const std::uint32_t index : triangle.m_indices) {
                if (index < mesh.m_vertices.size()) {
                    EXPECT_EQ(side_of(result.m_distances.m_values[index]), triangle.m_side);
                } else {
                    EXPECT_LT(index - mesh.m_vertices.size(), result.m_split.m_vertices.size());
                }
            }
        }
    });
}

// Los tres pedazos de un triángulo suman su área y miran hacia donde miraba él. Como los demás
// triángulos no cambian, el área total se conserva.
TEST(SlicingProperty, ThePiecesOfATriangleAddUpToItsArea) {
    for_random_cuts([](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        const auto &triangles = result.m_split.m_triangles;
        ASSERT_EQ(triangles.size(), 3 * result.m_section.m_segments.size());
        for (std::size_t i = 0; i < triangles.size(); i += 3) {
            const std::size_t source = 3 * std::size_t{triangles[i].m_source};
            const vec3 whole = area_vector(mesh.m_vertices[mesh.m_indices[source]].m_position,
                                           mesh.m_vertices[mesh.m_indices[source + 1]].m_position,
                                           mesh.m_vertices[mesh.m_indices[source + 2]].m_position);
            vec3 total;
            float area = 0.0F;
            for (std::size_t piece = i; piece < i + 3; ++piece) {
                const auto [a, b, c] = triangles[piece].m_indices;
                const vec3 part = area_vector(position_of(mesh, result.m_split, a),
                                              position_of(mesh, result.m_split, b),
                                              position_of(mesh, result.m_split, c));
                total = total + part;
                area += length(part);
            }
            EXPECT_TRUE(nearly_equal(total, whole, 1e-5F));
            EXPECT_NEAR(area, length(whole), 1e-5F);
        }
    });
}

// Las aristas cruzadas, contadas aparte recorriendo todos los triángulos: hay un punto por cada
// una, ni más ni menos, y como la malla es cerrada, cada punto empieza un segmento y termina
// otro.
TEST(SlicingProperty, EachCrossedWeldedEdgeHasOnePoint) {
    for_random_cuts([](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        std::set<edge> expected;
        for (std::size_t i = 0; i < mesh.m_indices.size(); ++i) {
            const std::size_t next = i % 3 == 2 ? i - 2 : i + 1;
            const std::uint32_t a = mesh.m_weld[mesh.m_indices[i]];
            const std::uint32_t b = mesh.m_weld[mesh.m_indices[next]];
            if (side_of(result.m_distances.m_values[a]) !=
                side_of(result.m_distances.m_values[b])) {
                expected.insert({std::min(a, b), std::max(a, b)});
            }
        }
        std::set<edge> found;
        for (const cut_point &point : result.m_section.m_points) {
            found.insert({point.m_low, point.m_high});
        }
        EXPECT_EQ(result.m_section.m_points.size(), expected.size());
        EXPECT_EQ(found, expected);

        std::vector<int> starts(expected.size(), 0);
        std::vector<int> ends(expected.size(), 0);
        for (const cut_segment &segment : result.m_section.m_segments) {
            ++starts[segment.m_from];
            ++ends[segment.m_to];
        }
        EXPECT_EQ(starts, std::vector<int>(expected.size(), 1));
        EXPECT_EQ(ends, std::vector<int>(expected.size(), 1));
    });
}

// Los contornos se reparten los segmentos de la sección, sin que falte ni sobre ninguno, y cada
// uno es una vuelta cerrada dentro de una sola cáscara.
TEST(SlicingProperty, EachSegmentIsInOneClosedContour) {
    for_random_cuts([](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        const auto &segments = result.m_contours.m_segments;
        std::uint32_t next_first = 0;
        std::uint32_t last_start = 0;
        for (const contour &loop : result.m_contours.m_contours) {
            EXPECT_EQ(loop.m_first, next_first);
            next_first += loop.m_count;
            ASSERT_GE(loop.m_count, 3U);
            ASSERT_LE(next_first, segments.size());

            // Numerados por su primer triángulo, que es el menor de los suyos.
            const std::uint32_t start = segments[loop.m_first].m_triangle;
            EXPECT_TRUE(loop.m_first == 0 || start > last_start);
            last_start = start;
            std::uint32_t end_of_previous = segments[next_first - 1].m_to;
            for (std::uint32_t i = loop.m_first; i < next_first; ++i) {
                EXPECT_EQ(segments[i].m_from, end_of_previous);
                end_of_previous = segments[i].m_to;
                EXPECT_GE(segments[i].m_triangle, start);
                const std::size_t corner = 3 * std::size_t{segments[i].m_triangle};
                EXPECT_EQ(mesh.m_shells[mesh.m_indices[corner]], loop.m_shell);
            }
        }
        EXPECT_EQ(next_first, segments.size());

        // Los mismos segmentos, sin cambiar: de vuelta en el orden de los triángulos, son los de
        // la sección.
        std::vector<cut_segment> sorted(segments.begin(), segments.end());
        std::ranges::sort(sorted, {}, &cut_segment::m_triangle);
        EXPECT_TRUE(std::ranges::equal(
            sorted, result.m_section.m_segments, [](const cut_segment &a, const cut_segment &b) {
                return a.m_from == b.m_from && a.m_to == b.m_to && a.m_triangle == b.m_triangle;
            }));
    });
}

// Cada lado, con su tapa, es una superficie cerrada: cada arista está en dos triángulos, uno en
// cada sentido. Vale para cualquier contorno, también para uno dentro de otro (la dona acostada):
// que un hueco quede tapado no abre la superficie.
TEST(SlicingProperty, EachSideIsClosedByItsCap) {
    for_random_cuts([](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        for (const plane_side side : {plane_side::positive, plane_side::negative}) {
            std::vector<edge> edges;
            const auto add = [&edges](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
                edges.insert(edges.end(), {{a, b}, {b, c}, {c, a}});
            };
            // Los vértices de la malla, soldados; después de ellos, los puntos de corte. La piel y
            // la tapa nombran igual el punto que comparten.
            const auto originals = static_cast<std::uint32_t>(mesh.m_vertices.size());
            const auto points = static_cast<std::uint32_t>(result.m_section.m_points.size());
            const auto welded = [&](std::uint32_t index) {
                return index < originals
                           ? mesh.m_weld[index]
                           : originals + result.m_split.m_vertices[index - originals].m_point;
            };

            std::set<std::uint32_t> crossed;
            for (const split_triangle &triangle : result.m_split.m_triangles) {
                crossed.insert(triangle.m_source);
                if (triangle.m_side == side) {
                    const auto [a, b, c] = triangle.m_indices;
                    add(welded(a), welded(b), welded(c));
                }
            }
            for (std::uint32_t i = 0; i < mesh.m_indices.size(); i += 3) {
                const std::uint32_t first = mesh.m_indices[i];
                if (!crossed.contains(i / 3) &&
                    side_of(result.m_distances.m_values[first]) == side) {
                    add(welded(first), welded(mesh.m_indices[i + 1]),
                        welded(mesh.m_indices[i + 2]));
                }
            }
            for (const cap_triangle &triangle : result.m_caps.m_triangles) {
                if (triangle.m_side == side) {
                    const auto [a, b, c] = triangle.m_indices;
                    add(originals + a % points, originals + b % points, originals + c % points);
                }
            }

            std::ranges::sort(edges);
            const auto repeated = std::ranges::adjacent_find(edges);
            EXPECT_EQ(repeated, edges.end())
                << "repetida: " << repeated->first << " → " << repeated->second;
            for (const auto &[from, to] : edges) {
                EXPECT_TRUE(std::ranges::binary_search(edges, edge{to, from}))
                    << "falta la vuelta de " << from << " → " << to;
            }
        }
    });
}

// En cada lado, los triángulos de un contorno suman su área mirando hacia afuera, y ninguno está
// encima de otro: la suma sin signo es la misma. Uno invertido mira entero hacia adentro.
TEST(SlicingProperty, EachCapFillsItsContourFacingOutward) {
    for_random_cuts([](const test_mesh & /*mesh*/, const plane &by, const slice &result) {
        const auto &contours = result.m_contours.m_contours;
        for (const plane_side side : {plane_side::positive, plane_side::negative}) {
            const vec3 outward = side == plane_side::positive ? -by.normal() : by.normal();
            std::vector<float> signed_sums(contours.size(), 0.0F);
            std::vector<float> absolute_sums(contours.size(), 0.0F);
            for (const cap_triangle &triangle : result.m_caps.m_triangles) {
                if (triangle.m_side != side) {
                    continue;
                }
                const mesh_vertex &a = result.m_caps.m_vertices[triangle.m_indices[0]];
                const mesh_vertex &b = result.m_caps.m_vertices[triangle.m_indices[1]];
                const mesh_vertex &c = result.m_caps.m_vertices[triangle.m_indices[2]];
                EXPECT_TRUE(same_position(a.m_normal, outward));
                const float area =
                    0.5F * dot(area_vector(a.m_position, b.m_position, c.m_position), outward);
                signed_sums[triangle.m_contour] += area;
                absolute_sums[triangle.m_contour] += std::fabs(area);
            }
            for (std::size_t i = 0; i < contours.size(); ++i) {
                // El área del contorno, con la fórmula del cordón en 3D: no usa los triángulos.
                vec3 loop;
                const vec3 origin = result.m_section.m_points[0].m_position;
                for (std::uint32_t k = 0; k < contours[i].m_count; ++k) {
                    const cut_segment &segment =
                        result.m_contours.m_segments[contours[i].m_first + k];
                    loop =
                        loop + cross(result.m_section.m_points[segment.m_from].m_position - origin,
                                     result.m_section.m_points[segment.m_to].m_position - origin);
                }
                const float area = 0.5F * dot(loop, by.normal());
                EXPECT_NEAR(signed_sums[i], area, 1e-5F);
                EXPECT_NEAR(absolute_sums[i], std::fabs(area), 1e-5F);
            }
        }
    });
}

// Cada pedazo es una superficie cerrada, y juntos tienen el volumen de la malla. La suma sola no
// alcanza: las dos tapas de un contorno se cancelan, así que daría bien aunque un triángulo
// estuviera en el pedazo equivocado. Por eso cada pedazo se mira también por separado: cerrado, y
// con un volumen que no es negativo. Uno negativo sería una superficie dada vuelta, como el piso de
// un hueco separado de su pared.
TEST(SlicingProperty, EachPieceIsClosedAndTheirVolumesAddUp) {
    slicing_memory memory;
    for_random_cuts([&memory](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        const mesh_pieces pieces = pieces_of(mesh, result, memory);
        if (pieces.m_pieces.empty()) {
            EXPECT_TRUE(result.m_section.m_segments.empty());
            return;
        }
        float whole = 0.0F;
        for (std::size_t i = 0; i < mesh.m_indices.size(); i += 3) {
            whole += dot(mesh.m_vertices[mesh.m_indices[i]].m_position,
                         cross(mesh.m_vertices[mesh.m_indices[i + 1]].m_position,
                               mesh.m_vertices[mesh.m_indices[i + 2]].m_position)) /
                     6.0F;
        }
        float total = 0.0F;
        for (const piece &one : pieces.m_pieces) {
            const auto surface = surface_of(mesh, pieces, one);
            EXPECT_TRUE(is_closed(surface));
            const float volume = volume_of(surface);
            EXPECT_GE(volume, -1e-5F);
            total += volume;
        }
        EXPECT_NEAR(total, whole, 1e-4F);
    });
}

// Los pedazos se reparten los triángulos sin que falte ni sobre ninguno, y nada de un pedazo está
// del otro lado del plano.
TEST(SlicingProperty, EachTriangleIsInOnePieceOfItsSide) {
    slicing_memory memory;
    for_random_cuts([&memory](const test_mesh &mesh, const plane & /*by*/, const slice &result) {
        const mesh_pieces pieces = pieces_of(mesh, result, memory);
        if (pieces.m_pieces.empty()) {
            return;
        }
        // El plano cruza un triángulo por segmento.
        const std::size_t crossed = 3 * result.m_section.m_segments.size();
        EXPECT_EQ(pieces.m_model_indices.size(), mesh.m_indices.size() - crossed);
        EXPECT_EQ(pieces.m_indices.size(),
                  3 * (result.m_split.m_triangles.size() + result.m_caps.m_triangles.size()));

        const auto originals = static_cast<std::uint32_t>(mesh.m_vertices.size());
        for (const piece &one : pieces.m_pieces) {
            for (const auto &triangle : surface_of(mesh, pieces, one)) {
                for (const auto &corner : triangle) {
                    if (corner.m_place < originals) {
                        EXPECT_EQ(side_of(result.m_distances.m_values[corner.m_place]), one.m_side);
                    }
                }
            }
        }
    });
}

// Cada punto está sobre el plano, salvo el redondeo, y todos sus vértices nuevos están justo en
// él: entre los dos lados de una costura no queda una grieta.
TEST(SlicingProperty, TheNewVerticesAreExactlyOnTheirPointAndNearThePlane) {
    for_random_cuts([](const test_mesh & /*mesh*/, const plane &by, const slice &result) {
        for (const cut_point &point : result.m_section.m_points) {
            EXPECT_GE(point.m_t, 0.0F);
            EXPECT_LE(point.m_t, 1.0F);
            EXPECT_NEAR(signed_distance(by, point.m_position), 0.0F, 1e-6F);
        }
        for (const cut_vertex &vertex : result.m_split.m_vertices) {
            EXPECT_TRUE(same_position(vertex.m_vertex.m_position,
                                      result.m_section.m_points[vertex.m_point].m_position));
            EXPECT_NEAR(length(vertex.m_vertex.m_normal), 1.0F, 1e-5F);
        }
    });
}

// Todos los campos de un tipo, comparados por sus bits: con el == de los floats, 0 y −0 serían
// iguales. Sirve para los tipos hechos solo de floats y enteros de 32 bits, que no tienen bytes
// de relleno.
struct same_bits {
    template <typename T> bool operator()(const T &a, const T &b) const {
        static_assert(sizeof(T) % sizeof(std::uint32_t) == 0);
        using words = std::array<std::uint32_t, sizeof(T) / sizeof(std::uint32_t)>;
        return std::bit_cast<words>(a) == std::bit_cast<words>(b);
    }
};

// Cortar dos veces lo mismo da lo mismo, bit a bit y en el mismo orden, aunque la segunda vez la
// memoria tenga basura de la primera.
TEST(SlicingProperty, TheSameCutGivesTheSameResult) {
    slicing_memory other;
    slicing_memory for_pieces;
    slicing_memory for_other_pieces;
    for_random_cuts([&](const test_mesh &mesh, const plane &by, const slice &result) {
        other.m_out.reset();
        const slice again = cut(mesh, by, other);
        const mesh_pieces pieces = pieces_of(mesh, result, for_pieces);
        const mesh_pieces other_pieces = pieces_of(mesh, again, for_other_pieces);
        EXPECT_TRUE(std::ranges::equal(result.m_distances.m_values, again.m_distances.m_values,
                                       same_bits{}));
        EXPECT_TRUE(
            std::ranges::equal(result.m_section.m_points, again.m_section.m_points, same_bits{}));
        EXPECT_TRUE(std::ranges::equal(result.m_section.m_segments, again.m_section.m_segments,
                                       same_bits{}));
        EXPECT_TRUE(std::ranges::equal(result.m_contours.m_segments, again.m_contours.m_segments,
                                       same_bits{}));
        EXPECT_TRUE(std::ranges::equal(result.m_contours.m_contours, again.m_contours.m_contours,
                                       same_bits{}));
        EXPECT_TRUE(
            std::ranges::equal(result.m_caps.m_vertices, again.m_caps.m_vertices, same_bits{}));
        EXPECT_EQ(result.m_caps.m_forced_ears, again.m_caps.m_forced_ears);
        EXPECT_TRUE(
            std::ranges::equal(result.m_split.m_vertices, again.m_split.m_vertices, same_bits{}));
        EXPECT_TRUE(std::ranges::equal(pieces.m_model_indices, other_pieces.m_model_indices));
        EXPECT_TRUE(std::ranges::equal(pieces.m_vertices, other_pieces.m_vertices, same_bits{}));
        EXPECT_TRUE(std::ranges::equal(pieces.m_origins, other_pieces.m_origins));
        EXPECT_TRUE(std::ranges::equal(pieces.m_indices, other_pieces.m_indices));
        // El lado ocupa un byte y deja relleno: estos se comparan campo por campo.
        EXPECT_TRUE(std::ranges::equal(
            pieces.m_pieces, other_pieces.m_pieces, [](const piece &a, const piece &b) {
                return a.m_side == b.m_side && a.m_first_model_index == b.m_first_model_index &&
                       a.m_model_index_count == b.m_model_index_count &&
                       a.m_first_vertex == b.m_first_vertex &&
                       a.m_vertex_count == b.m_vertex_count && a.m_first_index == b.m_first_index &&
                       a.m_skin_index_count == b.m_skin_index_count &&
                       a.m_cap_index_count == b.m_cap_index_count;
            }));
        EXPECT_TRUE(std::ranges::equal(result.m_caps.m_triangles, again.m_caps.m_triangles,
                                       [](const cap_triangle &a, const cap_triangle &b) {
                                           return a.m_indices == b.m_indices &&
                                                  a.m_contour == b.m_contour &&
                                                  a.m_side == b.m_side;
                                       }));
        EXPECT_TRUE(std::ranges::equal(result.m_split.m_triangles, again.m_split.m_triangles,
                                       [](const split_triangle &a, const split_triangle &b) {
                                           return a.m_indices == b.m_indices &&
                                                  a.m_source == b.m_source && a.m_side == b.m_side;
                                       }));
    });
}

} // namespace
