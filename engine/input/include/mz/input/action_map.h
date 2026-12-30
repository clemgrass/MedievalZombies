#pragma once

// action_map: convierte lo que hicieron el teclado y el mouse en un paso (step_input.h) en las
// acciones que recibe la simulación (action.h).
//
//   loop.run_frame(now_ns, simulation::running, world,
//       [&](arena &step_memory, std::uint64_t step_end_ns) {
//           const step_actions &actions = map.step(pending.take_step(step_end_ns));
//           ...                                  // los sistemas del paso
//           if (blade_stuck) {
//               map.open_sequence({.m_allowed = {action::attack}, .m_rapid = {action::attack}});
//           }
//       }, ...);
//
// Cada momento del juego es un contexto, que dice qué acciones se escuchan. Van uno encima de
// otro, y el de más arriba tapa por completo a los demás:
//
//   menu        moverse por el menú, aceptar y volver
//   cinematic   saltar y pausar
//   sequence    el juego, con solo lo que permite quien la abre, y pausar
//   game        todo lo del juego; siempre está abierto
//
// Las acciones de cada paso se arman justo antes de correrlo, nunca todas al empezar el frame: un
// contexto que abre un paso vale desde el siguiente, corran los dos en el mismo frame o no.
//
// Cuando cambia el contexto que manda, los botones apretados se cancelan: su acción queda suelta,
// pero sin contar una suelta, y no vuelve a contar hasta que se suelten y se aprieten otra vez.
// Así, pausar en medio de una carga no lanza el tajo, y el Esc que abrió el menú no lo cierra.
// Moverse sí continúa, si las teclas siguen apretadas.

#include "mz/input/action.h"
#include "mz/input/analog.h"
#include "mz/input/controls.h"
#include "mz/input/step_input.h"
#include "mz/input/triggers.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mz::input {

// De abajo hacia arriba.
enum class input_context : std::uint8_t { game, sequence, cinematic, menu };

inline constexpr std::size_t input_context_count =
    static_cast<std::size_t>(input_context::menu) + 1;

// Lo que se escucha durante una secuencia. Pausar se puede siempre.
struct sequence_rules {
    // Las llaves dejan nombrar solo algunos campos: sin ellas, el compilador avisa que falta uno.
    // NOLINTBEGIN(readability-redundant-member-init)
    action_set m_allowed{};
    // Las que piden presionar rápido. Quien no puede, las mantiene (m_hold_to_repeat).
    action_set m_rapid{};
    // NOLINTEND(readability-redundant-member-init)
    bool m_move = false;
    bool m_guide = false;
};

// Lo que elige el jugador. La simulación nunca lo ve: recibe el resultado.
struct player_options {
    // De min_sensitivity a max_sensitivity.
    float m_mouse_sensitivity = 1.0F;
    axis_inversion m_mouse_invert{};
    // Tocar una vez para empezar y otra para terminar, en vez de mantener.
    bool m_toggle_aim = false;
    bool m_toggle_jog = false;
    // Mantener en vez de presionar rápido.
    bool m_hold_to_repeat = false;
};

class action_map {
public:
    explicit action_map(const controls &bindings, const player_options &options = {})
        : m_controls(bindings), m_options(options) {}

    // Abre la cinemática o el menú. Si ya estaba abierto, no cambia nada.
    void open(input_context which);
    // Abre la secuencia, o le cambia las reglas si ya estaba abierta. Otras reglas son otro
    // contexto, y cancelan los botones apretados; con las mismas, no cambia nada.
    void open_sequence(const sequence_rules &rules);
    // Cierra cualquiera menos el juego. Si no estaba abierto, no cambia nada.
    void close(input_context which);

    // El que manda: el más alto de los abiertos.
    [[nodiscard]] input_context active() const;

    // Las acciones de un paso. Se llama una vez por paso, en orden. Con el juego detenido, una vez
    // por frame, con todo lo que llegó hasta ahí: así el input no se acumula para el primer paso
    // al volver. La referencia vale hasta la próxima llamada.
    [[nodiscard]] const step_actions &step(const step_input &input);

private:
    // Lo que se escucha ahora.
    [[nodiscard]] sequence_rules active_rules() const;
    void cancel_held_buttons();
    // Un botón tal como cuenta para las acciones: sin lo que viene de antes de cancelarlo.
    [[nodiscard]] button_state counted(std::size_t button, const step_input &input) const;
    // Lo mismo, sumando las dos entradas de una acción.
    [[nodiscard]] button_state counted(const bound_inputs &inputs, const step_input &input) const;
    // Lo que sale del disparador de la acción, o el mismo botón si no tiene uno.
    [[nodiscard]] button_state triggered(action which, const button_state &button,
                                         const sequence_rules &rules);

    controls m_controls;
    player_options m_options;
    sequence_rules m_sequence;
    std::array<bool, input_context_count> m_open{true};

    // Los botones que quedaron apretados al final del último paso, y los que además están
    // cancelados.
    std::array<bool, button_count> m_down{};
    std::array<bool, button_count> m_cancelled{};

    toggle_trigger m_aim_toggle;
    toggle_trigger m_jog_toggle;
    hold_trigger m_skip_hold;
    std::array<repeat_trigger, action_count> m_repeats{};

    step_actions m_actions;
};

} // namespace mz::input
