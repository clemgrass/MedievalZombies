#pragma once

// El mundo del juego: sus componentes y la lista que los junta.
//
//   la sala        transform, model
//   el poste       transform, model, sliceable
//   un pedazo      transform, previous_transform, model, severed_piece
//                  y sliding, si es del lado que se separa

#include "mz/core/state_hash.h"
#include "mz/core/state_hasher.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/core/world.h"
#include "mz/core/zone.h"
#include "mz/slicing/piece_store.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mz::game {

// Los modelos del juego. Es un número y no un puntero a la malla porque hay dos: la de la CPU, que
// lee el corte, y la de la GPU, que lee el render. Cada uno busca la suya en su lista.
enum class model_id : std::uint8_t { room, training_post };
inline constexpr std::size_t model_count = 2;

// De qué modelo es la entidad. La de un pedazo es la del modelo del que salió: usa sus vértices.
struct model {
    static constexpr std::string_view name = "modelo";
    model_id m_id = model_id::room;
};
inline void hash_fields(core::state_hasher &h, const model &m) {
    MZ_TRACE_ONLY();
    const auto &[id] = m;
    h.mix(static_cast<std::uint8_t>(id));
}

// Se puede cortar, y está entera. No guarda nada: tenerla es lo que cuenta.
struct sliceable {
    static constexpr std::string_view name = "cortable";
};
inline void hash_fields(core::state_hasher & /*h*/, const sliceable & /*s*/) { MZ_TRACE_ONLY(); }

// Un pedazo de un modelo cortado. Su geometría vive en el almacén de los pedazos, y la destruye
// quien destruye la entidad.
struct severed_piece {
    static constexpr std::string_view name = "pedazo";
    slicing::piece_handle m_geometry;
};
inline void hash_fields(core::state_hasher &h, const severed_piece &p) {
    MZ_TRACE_ONLY();
    const auto &[geometry] = p;
    h.mix(geometry);
}

// Avanza sola y se va frenando. Es lo que separa a los pedazos mientras no hay física.
struct sliding {
    static constexpr std::string_view name = "deslizamiento";
    // En metros por segundo.
    core::vec3 m_velocity;
};
inline void hash_fields(core::state_hasher &h, const sliding &s) {
    MZ_TRACE_ONLY();
    const auto &[velocity] = s;
    h.mix(velocity);
}

using game_world = core::world<core::transform, core::previous_transform, model, sliceable,
                               severed_piece, sliding>;
static_assert(core::hashable_world<game_world>,
              "a un componente le falta hash_fields() o is_presentation (mz/core/state_hash.h)");

} // namespace mz::game
