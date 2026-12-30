#include "mz/input/triggers.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

namespace mz::input {

button_state hold_trigger::step(const button_state &button, std::uint32_t steps) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(steps > 0, "mantener un botón 0 pasos es apretarlo: no necesita hold_trigger");
    if (!held_throughout(button)) {
        const bool was_done = m_done;
        cancel();
        return {.m_releases = was_done ? 1U : 0U};
    }
    if (m_done) {
        return {.m_down = true};
    }
    ++m_held_steps;
    m_done = m_held_steps >= steps;
    return {.m_presses = m_done ? 1U : 0U, .m_down = m_done};
}

button_state toggle_trigger::step(const button_state &button) {
    MZ_TRACE_ONLY();
    // Cada presión lo cambia. De una cantidad impar, la que sobra va en el sentido de la primera.
    const std::uint32_t first = (button.m_presses + 1) / 2;
    const std::uint32_t second = button.m_presses / 2;
    const bool was_on = m_on;
    m_on = m_on != (button.m_presses % 2 == 1);
    return {.m_presses = was_on ? second : first,
            .m_releases = was_on ? first : second,
            .m_down = m_on};
}

button_state repeat_trigger::step(const button_state &button, std::uint32_t interval) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(interval > 0, "repeat_trigger necesita al menos 1 paso entre dos presiones");
    if (!held_throughout(button)) {
        m_held_steps = 0;
        return button;
    }
    ++m_held_steps;
    if (m_held_steps < interval) {
        return button;
    }
    m_held_steps = 0;
    // Como si la mano lo hubiera soltado y vuelto a apretar.
    return {.m_presses = 1, .m_releases = 1, .m_down = true};
}

} // namespace mz::input
