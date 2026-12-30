#pragma once

// La escena del juego: sus entidades, lo que hace la simulación en un paso y lo que se dibuja.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/state_hash.h"
#include "mz/core/state_hasher.h"
#include "mz/core/transform.h"
#include "mz/core/world.h"
#include "mz/core/zone.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/renderer/static_mesh.h"

#include <cstdint>
#include <string_view>

namespace mz::game {

// Con qué malla se dibuja la entidad.
struct drawable {
    static constexpr std::string_view name = "dibujable";
    // Solo la lee el render. Además es un puntero: cambia en cada ejecución, y el hash del estado
    // no.
    static constexpr bool is_presentation = true;
    const renderer::static_mesh *m_mesh = nullptr;
};

// Va y viene de lado a lado. Es lo único que se mueve por ahora, para que se vea que el render
// interpola.
// TODO(#152): quitarlo cuando los pedazos del corte se muevan.
struct sway {
    static constexpr std::string_view name = "vaivén";
    // En qué paso de la ida y vuelta está.
    std::uint32_t m_step = 0;
};
inline void hash_fields(core::state_hasher &h, const sway &s) {
    MZ_TRACE_ONLY();
    const auto &[step] = s;
    h.mix(step);
}

using game_world = core::world<core::transform, core::previous_transform, drawable, sway>;
static_assert(core::hashable_world<game_world>,
              "a un componente le falta hash_fields() o is_presentation (mz/core/state_hash.h)");

// La sala, quieta, y el poste de entrenamiento, que se mueve. Las mallas tienen que vivir más que
// el mundo.
void create_scene(game_world &world, const renderer::static_mesh &room,
                  const renderer::static_mesh &training_post);

// Los sistemas de un paso de simulación.
void simulate_step(game_world &world);

// Lo que se dibuja en este frame, en `frame_memory`: lo que tiene previous_transform, a la altura
// de `alpha` entre los dos últimos pasos; lo demás, donde está.
[[nodiscard]] core::fixed_vector<renderer::mesh_instance>
instances_to_draw(const game_world &world, float alpha, core::arena &frame_memory);

} // namespace mz::game
