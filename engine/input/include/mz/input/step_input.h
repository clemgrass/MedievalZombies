#pragma once

// step_input: lo que hicieron el teclado y el mouse durante un paso de la simulación, ya sumado.
// Lo arma pending_input.h.
//
// Un botón lleva contadores y no solo "está apretado": un toque que empieza y termina dentro del
// mismo paso deja el botón suelto al final, y el estado solo no lo mostraría.

#include "mz/platform/key.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mz::input {

struct button_state {
    // Cuántas veces bajó y cuántas subió durante el paso.
    std::uint32_t m_presses = 0;
    std::uint32_t m_releases = 0;
    // Cómo quedó al final del paso.
    bool m_down = false;
};

// Si estuvo apretado todo el paso, sin soltarlo ni un momento.
[[nodiscard]] constexpr bool held_throughout(const button_state &button) {
    return button.m_down && button.m_presses == 0;
}

// Las teclas y los botones del mouse van en un solo arreglo: primero las teclas.
inline constexpr std::size_t button_count = platform::key_count + platform::mouse_button_count;

[[nodiscard]] constexpr std::size_t button_index(platform::key which) {
    return static_cast<std::size_t>(which);
}
[[nodiscard]] constexpr std::size_t button_index(platform::mouse_button which) {
    return platform::key_count + static_cast<std::size_t>(which);
}

struct step_input {
    std::array<button_state, button_count> m_buttons{};
    // Cuánto se movió el mouse, en cuentas. De 64 bits: la suma de muchos eventos no se desborda.
    std::int64_t m_motion_x = 0;
    std::int64_t m_motion_y = 0;

    [[nodiscard]] const button_state &operator[](platform::key which) const {
        return m_buttons[button_index(which)];
    }
    [[nodiscard]] const button_state &operator[](platform::mouse_button which) const {
        return m_buttons[button_index(which)];
    }
};

} // namespace mz::input
