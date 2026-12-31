#pragma once

// El sistema del corte: cumple los pedidos de un paso. Por cada uno corta la malla del blanco,
// guarda los pedazos en el almacén, crea una entidad por pedazo y marca la original para
// destruirla.
//
//   pedido ─> plano al espacio de la malla ─> cut_mesh() ─> piece_store ─> una entidad por pedazo
//
// Vive en el juego y no en engine/slicing porque decide cosas del juego: qué componentes tiene un
// pedazo y cómo se separa.

#include "mz/core/arena.h"
#include "mz/core/scratch.h"
#include "mz/game/game_world.h"
#include "mz/slicing/cut.h"
#include "mz/slicing/mesh.h"
#include "mz/slicing/piece_store.h"
#include "mz/slicing/slice_request.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace mz::game {

// La malla que lee el corte, por model_id. Queda vacía en los modelos que no se cortan.
using sliceable_meshes = std::array<slicing::sliceable_mesh, model_count>;

// Lo que usa un paso y no es del mundo. Todo vive más que el paso, menos lo que se pida a
// m_step_memory.
struct step_resources {
    const sliceable_meshes &m_meshes;
    slicing::piece_store &m_pieces;
    core::arena &m_step_memory;
    core::scratch_arenas &m_scratch;
};

// Cumple un pedido. No cambia nada si el plano no toca al blanco, si otro pedido del paso ya lo
// cortó, o si hay un error, que es de la malla y no del tajo.
[[nodiscard]] std::optional<slicing::cut_error>
slice(const slicing::slice_request &request, game_world &world, const step_resources &resources);

// Cumple todos, en orden. Un error se escribe en stderr y el blanco queda entero; en Debug, además
// aborta: el cocinador tendría que haber rechazado esa malla.
void cut_requested(std::span<const slicing::slice_request> requests, game_world &world,
                   const step_resources &resources);

// El error en palabras, escrito en `buffer`.
[[nodiscard]] std::string_view describe(const slicing::cut_error &error, std::span<char> buffer);

} // namespace mz::game
