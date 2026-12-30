#include "mz/input/action_map.h"

#include "mz/core/assert.h"
#include "mz/core/cvar.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"

namespace mz::input {
namespace {

// Ninguna cuenta como parte de la simulación: cambian cómo se arman las acciones, y un replay
// guarda las acciones ya armadas.

// Con 0,05° por cuenta, 40° son 800 cuentas: 2 cm de un mouse de 1000 DPI.
MZ_CVAR core::cvar<float> mouse_degrees_per_count{
    {.m_name = "input.mouse_degrees_per_count",
     .m_default = 0.05F,
     .m_min = 0.01F,
     .m_max = 0.5F,
     .m_affects = core::cvar_affects::presentation,
     .m_description = "Cuánto gira la guía con una cuenta del mouse, en grados"}};

MZ_CVAR core::cvar<std::int32_t> skip_hold_steps{
    {.m_name = "input.skip_hold_steps",
     .m_default = 60,
     .m_min = 1,
     .m_max = 300,
     .m_affects = core::cvar_affects::presentation,
     .m_description = "Cuánto se mantiene el botón para saltar una cinemática, en pasos"}};

MZ_CVAR core::cvar<std::int32_t> repeat_interval_steps{
    {.m_name = "input.repeat_interval_steps",
     .m_default = 8,
     .m_min = 1,
     .m_max = 60,
     .m_affects = core::cvar_affects::presentation,
     .m_description = "Con mantener en vez de presionar rápido, cada cuántos pasos presiona"}};

bool same(const sequence_rules &a, const sequence_rules &b) {
    return a.m_allowed == b.m_allowed && a.m_rapid == b.m_rapid && a.m_move == b.m_move &&
           a.m_guide == b.m_guide;
}

// Si estaba apretado al empezar el paso. Presiones y sueltas se alternan, así que sale de restar.
bool was_down(const button_state &state) {
    return state.m_releases + (state.m_down ? 1U : 0U) > state.m_presses;
}

// Dos botones que dan la misma acción, como si fueran uno: apretado mientras alguno lo esté.
button_state merged(const button_state &a, const button_state &b) {
    if (held_throughout(a) || held_throughout(b)) {
        return {.m_down = true};
    }
    button_state total{.m_presses = a.m_presses + b.m_presses,
                       .m_releases = a.m_releases + b.m_releases,
                       .m_down = a.m_down || b.m_down};
    // Los dos a la vez cuentan una sola vez. La diferencia entre presiones y sueltas dice cuánto
    // sobra, porque tiene que ser lo que cambió el estado.
    const std::uint32_t started = was_down(a) || was_down(b) ? 1 : 0;
    const std::uint32_t ended = total.m_down ? 1 : 0;
    const std::uint32_t with_presses = started + total.m_presses;
    const std::uint32_t with_releases = ended + total.m_releases;
    if (with_presses > with_releases) {
        total.m_presses -= with_presses - with_releases;
    } else {
        total.m_releases -= with_releases - with_presses;
    }
    return total;
}

// Un toque que empezó y terminó dentro del paso también mueve.
float pushed(const bound_inputs &inputs, const step_input &input) {
    for (const std::uint8_t button : inputs.m_buttons) {
        const button_state &state = input.m_buttons[button];
        if (state.m_down || state.m_presses > 0) {
            return 1.0F;
        }
    }
    return 0.0F;
}

core::vec2 movement(const controls &bindings, const step_input &input) {
    const core::vec2 direction{pushed(bindings.m_right, input) - pushed(bindings.m_left, input),
                               pushed(bindings.m_forward, input) -
                                   pushed(bindings.m_backward, input)};
    // En diagonal mediría 1,41, y caminaría más rápido.
    return core::length_squared(direction) > 1.0F ? core::normalize(direction) : direction;
}

} // namespace

void action_map::open(input_context which) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(which != input_context::game, "el contexto del juego siempre está abierto");
    MZ_ASSERT(which != input_context::sequence,
              "una secuencia dice qué se escucha: se abre con open_sequence()");
    const input_context before = active();
    m_open[static_cast<std::size_t>(which)] = true;
    if (active() != before) {
        cancel_held_buttons();
    }
}

void action_map::open_sequence(const sequence_rules &rules) {
    MZ_TRACE_ONLY();
    const input_context before = active();
    const bool changed = before != input_context::sequence || !same(m_sequence, rules);
    m_sequence = rules;
    m_open[static_cast<std::size_t>(input_context::sequence)] = true;
    if (changed && active() == input_context::sequence) {
        cancel_held_buttons();
    }
}

void action_map::close(input_context which) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(which != input_context::game, "el contexto del juego siempre está abierto");
    const input_context before = active();
    m_open[static_cast<std::size_t>(which)] = false;
    if (active() != before) {
        cancel_held_buttons();
    }
}

input_context action_map::active() const {
    std::size_t highest = input_context_count - 1;
    while (!m_open[highest]) {
        --highest;
    }
    return static_cast<input_context>(highest);
}

sequence_rules action_map::active_rules() const {
    const input_context context = active();
    if (context == input_context::menu) {
        return {.m_allowed = {action::menu_up, action::menu_down, action::menu_left,
                              action::menu_right, action::menu_accept, action::menu_back}};
    }
    if (context == input_context::cinematic) {
        return {.m_allowed = {action::skip, action::pause}};
    }
    if (context == input_context::sequence) {
        sequence_rules rules = m_sequence;
        rules.m_allowed = rules.m_allowed.with(action::pause);
        return rules;
    }
    return {.m_allowed = {action::aim, action::attack, action::dodge, action::jog, action::interact,
                          action::pause, action::test_cut},
            .m_move = true,
            .m_guide = true};
}

void action_map::cancel_held_buttons() {
    // Lo que ya estaba cancelado sigue apretado, así que está en m_down.
    m_cancelled = m_down;
    m_aim_toggle.cancel();
    m_jog_toggle.cancel();
    m_skip_hold.cancel();
    for (repeat_trigger &repeat : m_repeats) {
        repeat.cancel();
    }
}

button_state action_map::counted(std::size_t button, const step_input &input) const {
    button_state state = input.m_buttons[button];
    if (!m_cancelled[button]) {
        return state;
    }
    if (state.m_releases == 0) {
        return {};
    }
    // La primera suelta es de la presión cancelada. Lo que viene después es nuevo.
    --state.m_releases;
    return state;
}

button_state action_map::counted(const bound_inputs &inputs, const step_input &input) const {
    return merged(counted(inputs.m_buttons[0], input), counted(inputs.m_buttons[1], input));
}

button_state action_map::triggered(action which, const button_state &button,
                                   const sequence_rules &rules) {
    if (which == action::skip) {
        return m_skip_hold.step(button, static_cast<std::uint32_t>(skip_hold_steps.get()));
    }
    if (which == action::aim && m_options.m_toggle_aim) {
        return m_aim_toggle.step(button);
    }
    if (which == action::jog && m_options.m_toggle_jog) {
        return m_jog_toggle.step(button);
    }
    if (m_options.m_hold_to_repeat && rules.m_rapid.contains(which)) {
        return m_repeats[static_cast<std::size_t>(which)].step(
            button, static_cast<std::uint32_t>(repeat_interval_steps.get()));
    }
    return button;
}

const step_actions &action_map::step(const step_input &input) {
    MZ_ZONE();
    const sequence_rules rules = active_rules();

    for (std::size_t i = 0; i < action_count; ++i) {
        const auto which = static_cast<action>(i);
        m_actions.m_buttons[i] = rules.m_allowed.contains(which)
                                     ? triggered(which, counted(m_controls[which], input), rules)
                                     : button_state{};
    }
    m_actions.m_move = rules.m_move ? movement(m_controls, input) : core::vec2{};
    m_actions.m_guide = rules.m_guide
                            ? mouse_degrees(input.m_motion_x, input.m_motion_y,
                                            {.m_degrees_per_count = mouse_degrees_per_count.get(),
                                             .m_sensitivity = m_options.m_mouse_sensitivity,
                                             .m_invert = m_options.m_mouse_invert})
                            : core::vec2{};

    for (std::size_t i = 0; i < button_count; ++i) {
        const button_state &state = input.m_buttons[i];
        m_down[i] = state.m_down;
        m_cancelled[i] = m_cancelled[i] && state.m_releases == 0;
    }
    return m_actions;
}

} // namespace mz::input
