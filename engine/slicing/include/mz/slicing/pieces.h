#pragma once

// El sexto paso del corte: los pedazos. Cada uno es una malla cerrada: la piel que quedó unida de
// un lado del plano, más sus tapas.
//
// Un corte puede dar más de dos: una "U" cortada a través de las dos patas da tres. El lado del
// plano no alcanza para separarlos; hay que mirar qué quedó unido con qué. Una arista que el plano
// no cruza une a sus dos vértices, y una cruzada los separa. Los vértices que quedan unidos, de
// arista en arista, son un pedazo.
//
// Un pedazo se dibuja en dos partes, para no copiar la malla entera:
//
//   - los triángulos que el plano no tocó: índices sobre los vértices del modelo, que no cambian
//     y se comparten entre todos los pedazos;
//   - los del borde del corte y los de la tapa, sobre vértices propios: los nuevos, y una copia de
//     los originales del borde.
//
// Un límite: si el plano corta un tazón por encima de su fondo, el piso del hueco y la pared de
// afuera solo se unen a través de la tapa. Aquí la tapa no une nada, y además se arma sin agujeros,
// así que el piso sale como un pedazo aparte, cerrado pero dado vuelta. Para quitarlo hacen falta
// las dos cosas: con una tapa agujereada y sin unir por ella, los dos pedazos quedarían abiertos.
// Con cáscaras convexas no pasa.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/mesh_format.h"
#include "mz/core/result.h"
#include "mz/core/scratch.h"
#include "mz/slicing/cap.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/mesh.h"
#include "mz/slicing/section.h"
#include "mz/slicing/split.h"

#include <cstddef>
#include <cstdint>

namespace mz::slicing {

// Cuántos vértices propios puede tener un pedazo: sus índices son de 16 bits, como los que apuntan
// al modelo (core::mesh_max_sliced_vertices).
inline constexpr std::size_t piece_max_vertices = 65'536;

// Un pedazo son tramos de las listas de mesh_pieces: desde `m_first_…`, tantos como dice su cuenta.
struct piece {
    plane_side m_side = plane_side::negative;

    // De m_model_indices: los triángulos que el plano no tocó.
    std::uint32_t m_first_model_index = 0;
    std::uint32_t m_model_index_count = 0;

    // De m_vertices y m_origins.
    std::uint32_t m_first_vertex = 0;
    std::uint32_t m_vertex_count = 0;

    // De m_indices: primero la piel y, enseguida, la tapa, que se dibuja con otro material.
    std::uint32_t m_first_index = 0;
    std::uint32_t m_skin_index_count = 0;
    std::uint32_t m_cap_index_count = 0;
};

struct mesh_pieces {
    // En el orden de los triángulos de la malla: cada pedazo se numera cuando aparece su primer
    // vértice.
    core::fixed_vector<piece> m_pieces;
    // Tres por triángulo, sobre los vértices de la malla.
    core::fixed_vector<std::uint16_t> m_model_indices;
    // Los vértices propios, un pedazo después del otro.
    core::fixed_vector<core::mesh_vertex> m_vertices;
    // De dónde salió cada vértice propio, en paralelo a m_vertices. Con n vértices en la malla, un
    // número menor que n es un vértice soldado, y n + p es el punto de corte p. Dos vértices de un
    // pedazo son el mismo lugar de la superficie si su origen es el mismo. La posición no sirve
    // para saberlo: si el plano pasa por un vértice, varios puntos de corte caen juntos.
    core::fixed_vector<std::uint32_t> m_origins;
    // Tres por triángulo, contados desde m_first_vertex del pedazo.
    core::fixed_vector<std::uint16_t> m_indices;
};

// Un pedazo que necesita más de piece_max_vertices vértices propios. La malla es válida, pero el
// plano cruza demasiados de sus triángulos.
struct oversized_piece {
    // Cuántos necesita.
    std::uint32_t m_vertices = 0;
};

// Los pedazos de la malla, en `out`. `distances`, `section`, `caps` y `split` son los de un mismo
// corte. Una cáscara que el plano no cruza es un pedazo aparte, con su lado. Si el plano no cruza
// nada, no hay pedazos: la malla queda como estaba. Con un error, no deja nada en `out`.
[[nodiscard]] core::result<mesh_pieces, oversized_piece>
build_pieces(const sliceable_mesh &mesh, const signed_distances &distances,
             const mesh_section &section, const section_caps &caps, const split_mesh &split,
             core::arena &out, core::scratch_arenas &scratch);

} // namespace mz::slicing
