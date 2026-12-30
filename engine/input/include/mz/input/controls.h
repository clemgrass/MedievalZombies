#pragma once

// controls: qué tecla o botón del mouse da cada acción. Es una sola tabla para todo el juego; lo
// que cambia con cada momento es qué acciones se escuchan (action_map.h).

#include "mz/input/action.h"
#include "mz/input/step_input.h"
#include "mz/platform/key.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>

namespace mz::input {

// Hasta dos entradas que dan lo mismo. Una sin usar es la tecla unknown, que nunca se aprieta.
struct bound_inputs {
    static_assert(button_count <= 256);
    static_assert(button_index(platform::key::unknown) == 0);
    // Posiciones de step_input::m_buttons.
    std::array<std::uint8_t, 2> m_buttons{};
};

// Lo que se puede asignar a una acción: una tecla o un botón del mouse.
template <typename T>
concept bindable = std::same_as<T, platform::key> || std::same_as<T, platform::mouse_button>;

template <bindable First, bindable Second = platform::key>
[[nodiscard]] constexpr bound_inputs bind(First first, Second second = platform::key::unknown) {
    return {.m_buttons = {static_cast<std::uint8_t>(button_index(first)),
                          static_cast<std::uint8_t>(button_index(second))}};
}

struct controls {
    std::array<bound_inputs, action_count> m_actions{};
    bound_inputs m_forward;
    bound_inputs m_backward;
    bound_inputs m_left;
    bound_inputs m_right;

    [[nodiscard]] constexpr bound_inputs &operator[](action which) {
        return m_actions[static_cast<std::size_t>(which)];
    }
};

// Los controles del juego mientras nadie los cambia: los de la tabla "Controles" de
// docs/vision/README.md.
[[nodiscard]] controls default_controls();

} // namespace mz::input
