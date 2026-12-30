#include "mz/input/pending_input.h"

#include "mz/core/zone.h"
#include "mz/platform/key.h"

#include <algorithm>
#include <optional>

namespace mz::input {
namespace {

using platform::event;
using platform::event_type;

bool is_press(const event &received) {
    return received.m_type == event_type::key_down ||
           received.m_type == event_type::mouse_button_down;
}

// Qué botón cambió. Vacío si el evento no es de un botón, o es de uno que no se conoce: varios
// comparten el nombre unknown, y no se sabría cuál se soltó.
std::optional<std::size_t> changed_button(const event &received) {
    switch (received.m_type) {
    case event_type::key_down:
    case event_type::key_up:
        if (received.m_key == platform::key::unknown) {
            return std::nullopt;
        }
        return button_index(received.m_key);
    case event_type::mouse_button_down:
    case event_type::mouse_button_up:
        if (received.m_button == platform::mouse_button::unknown) {
            return std::nullopt;
        }
        return button_index(received.m_button);
    default:
        return std::nullopt;
    }
}

// Suma un evento que ya pasó los filtros de receive().
void add(step_input &total, const event &received) {
    const std::optional<std::size_t> button = changed_button(received);
    if (!button) {
        total.m_motion_x += received.m_motion.m_x;
        total.m_motion_y += received.m_motion.m_y;
        return;
    }
    button_state &state = total.m_buttons[*button];
    state.m_down = is_press(received);
    ++(state.m_down ? state.m_presses : state.m_releases);
}

// Suma lo que pasó después de `total`.
void add(step_input &total, const step_input &later) {
    total.m_motion_x += later.m_motion_x;
    total.m_motion_y += later.m_motion_y;
    for (std::size_t i = 0; i < button_count; ++i) {
        const button_state &added = later.m_buttons[i];
        if (added.m_presses + added.m_releases == 0) {
            continue;
        }
        button_state &state = total.m_buttons[i];
        state.m_presses += added.m_presses;
        state.m_releases += added.m_releases;
        state.m_down = added.m_down;
    }
}

} // namespace

pending_input::pending_input(core::arena &memory)
    : m_events(memory, max_events, "eventos del input") {}

void pending_input::receive(const event &received, std::uint64_t now_ns) {
    MZ_TRACE_ONLY();
    const std::optional<std::size_t> button = changed_button(received);
    if (!button && received.m_type != event_type::mouse_moved) {
        return;
    }

    event accepted = received;
    accepted.m_timestamp_ns = std::min(received.m_timestamp_ns, now_ns);
    if (button) {
        last_received &last = m_last[*button];
        // La repetición automática, o una suelta sin su presión.
        if (last.m_down == is_press(received)) {
            return;
        }
        // Con una hora inválida, la suelta podría caer en un paso anterior al de su presión, y el
        // botón quedaría apretado.
        accepted.m_timestamp_ns = std::max(accepted.m_timestamp_ns, last.m_at_ns);
        last = {.m_at_ns = accepted.m_timestamp_ns, .m_down = is_press(received)};
    }
    m_latest_ns = std::max(m_latest_ns, accepted.m_timestamp_ns);

    if (!m_overflowed && !m_events.full()) {
        m_events.push_back(accepted);
        return;
    }
    if (!m_overflowed) {
        m_overflowed = true;
        m_overflow_at_ns = m_latest_ns;
    }
    add(m_overflow, accepted);
}

const step_input &pending_input::take_step(std::uint64_t step_end_ns) {
    MZ_ZONE();
    // De un paso a otro solo queda qué botones siguen apretados.
    for (button_state &state : m_step.m_buttons) {
        state = {.m_down = state.m_down};
    }
    m_step.m_motion_x = 0;
    m_step.m_motion_y = 0;

    // Se miran todos y no solo hasta el primero que espera: llegan casi en orden, pero uno con la
    // hora mal no tiene que demorar a los que vienen detrás.
    std::size_t waiting = 0;
    for (const event &candidate : m_events) {
        if (candidate.m_timestamp_ns < step_end_ns) {
            add(m_step, candidate);
        } else {
            m_events[waiting] = candidate;
            ++waiting;
        }
    }
    while (m_events.size() > waiting) {
        m_events.pop_back();
    }

    // Su hora es la más tardía de lo que había al llenarse, así que aquí ya salió todo lo anterior.
    if (m_overflowed && m_overflow_at_ns < step_end_ns) {
        add(m_step, m_overflow);
        m_overflow = {};
        m_overflowed = false;
    }
    return m_step;
}

} // namespace mz::input
