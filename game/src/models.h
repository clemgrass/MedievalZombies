#pragma once

// Los modelos que el juego carga al arrancar, antes del primer frame.

#include "mz/core/arena.h"
#include "mz/core/mesh_view.h"
#include "mz/core/result.h"

#include <span>
#include <string_view>

namespace mz::game {

struct models {
    core::mesh_view m_room;
    // Lo que se va a cortar: sus datos tienen que seguir en la CPU después de subirlos.
    core::mesh_view m_training_post;
};

// Los lee y los valida en `memory`, donde quedan. Si algo falla, el error es el texto para quien
// juega, escrito en `message`.
[[nodiscard]] core::result<models, std::string_view> load_models(core::arena &memory,
                                                                 std::span<char> message);

} // namespace mz::game
