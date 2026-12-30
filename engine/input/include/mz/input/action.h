#pragma once

// action: lo que el juego entiende. El gameplay pregunta "¿atacó?" y no "¿apretó el clic?": así
// cada mecánica se escribe una vez, y cambiar un control es cambiar una tabla (controls.h).

#include "mz/core/vec.h"
#include "mz/input/step_input.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace mz::input {

// Las acciones de botón. Moverse y guiar la espada van aparte, porque son dos ejes.
enum class action : std::uint8_t {
    aim,
    // El tajo rápido, o cargar y soltar: depende de si la caballera está apuntando.
    attack,
    dodge,
    jog,
    interact,
    pause,
    // Saltar la cinemática.
    skip,
    // El corte de prueba: parte el poste.
    test_cut,
    menu_up,
    menu_down,
    menu_left,
    menu_right,
    menu_accept,
    menu_back,
};

inline constexpr std::size_t action_count = static_cast<std::size_t>(action::menu_back) + 1;

// Un conjunto de acciones: action_set{action::aim, action::attack}.
class action_set {
public:
    constexpr action_set() = default;
    constexpr action_set(std::initializer_list<action> actions) {
        for (const action each : actions) {
            m_bits |= bit(each);
        }
    }

    [[nodiscard]] constexpr bool contains(action which) const { return (m_bits & bit(which)) != 0; }

    // El mismo conjunto, y además `which`.
    [[nodiscard]] constexpr action_set with(action which) const {
        action_set wider = *this;
        wider.m_bits |= bit(which);
        return wider;
    }

    friend constexpr bool operator==(action_set, action_set) = default;

private:
    static_assert(action_count <= 32);
    static constexpr std::uint32_t bit(action which) {
        return std::uint32_t{1} << static_cast<std::uint32_t>(which);
    }

    std::uint32_t m_bits = 0;
};

// Lo que recibe un paso de la simulación: es todo lo que sabe del jugador.
struct step_actions {
    std::array<button_state, action_count> m_buttons{};
    // Hacia dónde se mueve, de largo 0 a 1. X crece a la derecha, e Y hacia adelante.
    core::vec2 m_move;
    // Cuántos grados se movió la guía de la espada. X crece a la derecha, e Y hacia abajo, como
    // el mouse. Ya es un desplazamiento: no se multiplica por lo que dura el paso.
    core::vec2 m_guide;

    [[nodiscard]] const button_state &operator[](action which) const {
        return m_buttons[static_cast<std::size_t>(which)];
    }
};

} // namespace mz::input
