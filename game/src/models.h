#pragma once

// Los modelos que el juego carga al arrancar, antes del primer frame.

#include "mz/core/arena.h"
#include "mz/core/mesh_view.h"
#include "mz/core/result.h"
#include "mz/game/cutting.h"
#include "mz/game/game_world.h"

#include <array>
#include <span>
#include <string_view>

namespace mz::game {

// Los datos de cada modelo en la CPU, por model_id.
using model_views = std::array<core::mesh_view, model_count>;

// Los lee y los valida en `memory`, donde quedan. Si algo falla, el error es el texto para quien
// juega, escrito en `message`.
[[nodiscard]] core::result<model_views, std::string_view> load_models(core::arena &memory,
                                                                      std::span<char> message);

// Lo que lee el corte: los modelos que se pueden cortar. Apunta a los mismos datos, así que la
// memoria de load_models() tiene que seguir ahí después de subirlos a la GPU.
[[nodiscard]] sliceable_meshes meshes_to_slice(const model_views &models);

} // namespace mz::game
