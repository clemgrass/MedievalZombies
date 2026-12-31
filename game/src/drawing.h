#pragma once

// Del mundo a lo que se dibuja: lee los componentes de la simulación y busca la malla de cada uno.

#include "gpu_pieces.h"

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/game/game_world.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/renderer/static_mesh.h"

#include <array>

namespace mz::game {

// Las mallas de la GPU, por model_id.
using model_meshes = std::array<renderer::static_mesh, model_count>;

// Lo que se dibuja en este frame, en `frame_memory`: lo que tiene previous_transform, a la altura
// de `alpha` entre los dos últimos pasos; lo demás, donde está. Va después de gpu_pieces::sync().
// Las mallas y los pedazos tienen que seguir ahí hasta que se graben los comandos.
[[nodiscard]] core::fixed_vector<renderer::mesh_instance>
instances_to_draw(const game_world &world, const model_meshes &meshes, const gpu_pieces &pieces,
                  float alpha, core::arena &frame_memory);

} // namespace mz::game
