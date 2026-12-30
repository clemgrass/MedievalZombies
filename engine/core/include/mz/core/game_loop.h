#pragma once

// game_loop: el orden de un frame. Dice cuándo corre cada paso y cuándo se dibuja; qué
// se simula y qué se dibuja lo pone el juego.
//
//   game_loop loop{std::move(step_region), std::move(frame_region), platform->now_ns()};
//   while (jugando) {
//       loop.run_frame(
//           platform->now_ns(), simulation::running, world,
//           // el input del paso y los sistemas, una vez por paso
//           [&](arena &step_memory, std::uint64_t step_end_ns) { ... },
//           // el render, una vez por frame
//           [&](arena &frame_memory, float alpha) { ... });
//   }
//
// El final del paso es solo para saber qué input le toca. La simulación no lee la hora: con la
// misma partida grabada, la hora sería otra.
//
// Las dos arenas temporales son suyas. Un frame puede tener de 0 a 8 pasos: si todos
// compartieran la arena del frame, tendría que medir 8 veces más, y un paso podría leer por error
// lo que dejó el anterior. Lo que un paso le deja al render va en componentes.

#include "mz/core/arena.h"
#include "mz/core/fixed_timestep.h"
#include "mz/core/region.h"
#include "mz/core/transform.h"
#include "mz/core/zone.h"

#include <concepts>
#include <cstdint>
#include <utility>

namespace mz::core {

// Un mundo (world.h) con los dos componentes que el loop necesita para interpolar.
template <typename World>
concept simulated_world = requires(World &w) {
    { w.template table<transform>() } -> std::same_as<component_table<transform> &>;
    {
        w.template table<previous_transform>()
    } -> std::same_as<component_table<previous_transform> &>;
    w.destroy_marked();
};

enum class simulation : std::uint8_t {
    running,
    // 0 pasos, y el tiempo no se acumula: al seguir no hay un salto.
    held,
};

class game_loop {
public:
    game_loop(region &&step_block, region &&frame_block, std::uint64_t now_ns)
        : m_step_memory(std::move(step_block)), m_frame_memory(std::move(frame_block)),
          m_clock(now_ns) {}

    // Un frame entero: los pasos que toquen y después el render, siempre una vez. `systems` corre
    // la simulación de un paso y recibe cuándo termina, en la misma hora que `now_ns`; `render`
    // recibe el alfa.
    template <simulated_world World, std::invocable<arena &, std::uint64_t> Systems,
              std::invocable<arena &, float> Render>
    void run_frame(std::uint64_t now_ns, simulation state, World &world, Systems systems,
                   Render render) {
        // No es MZ_ZONE porque es una plantilla: su zona quedaría en el binario del juego y no en
        // el de engine_core, donde la busca tools/ci/zones.sh. Las zonas van en lo que llama.
        MZ_TRACE_ONLY();
        std::uint32_t steps = 0;
        if (state == simulation::running) {
            steps = m_clock.advance(now_ns);
        } else {
            m_clock.hold(now_ns);
        }
        for (std::uint32_t i = 0; i < steps; ++i) {
            save_previous(world.template table<transform>(),
                          world.template table<previous_transform>());
            systems(m_step_memory, m_clock.step_end_ns(steps - 1 - i));
            // Antes de vaciar la arena: los eventos del paso pueden nombrar a una entidad marcada.
            world.destroy_marked();
            m_step_memory.reset();
        }
        render(m_frame_memory, m_clock.alpha());
        m_frame_memory.reset();
    }

    // Para leer sus contadores (uso y pico).
    [[nodiscard]] const arena &step_memory() const { return m_step_memory; }
    [[nodiscard]] const arena &frame_memory() const { return m_frame_memory; }

private:
    arena m_step_memory;
    arena m_frame_memory;
    fixed_timestep m_clock;
};

} // namespace mz::core
