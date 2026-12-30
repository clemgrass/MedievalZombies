#pragma once

// press_buffer: el margen de una acción que se apretó un poco antes de poder hacerse. Si la
// caballera todavía se recupera de un golpe y se aprieta esquivar, esquiva apenas puede.
//
//   dodge.step(presses, window);
//   if (can_dodge && dodge.pending()) {
//       dodge.consume();
//       ...
//   }
//
// Recuerda una sola presión. Otra reinicia la cuenta, pero no se acumulan: dos toques seguidos no
// son dos esquives.
//
// Cuenta pasos y no milisegundos, porque es estado de la simulación.

#include "mz/core/zone.h"

#include <cstdint>

namespace mz::input {

class press_buffer {
public:
    // 100 ms. Es un punto de partida, que se ajusta jugando.
    static constexpr std::uint32_t default_window = 6;

    // Una vez por paso, antes de pending(). `presses` son las presiones de este paso. Una presión
    // vale en su paso y en los `window` siguientes: con 0, solo en el suyo.
    void step(std::uint32_t presses, std::uint32_t window) {
        MZ_TRACE_ONLY();
        if (presses > 0) {
            m_steps_left = window + 1;
        } else if (m_steps_left > 0) {
            --m_steps_left;
        }
    }

    // Hay una presión que todavía vale.
    [[nodiscard]] bool pending() const { return m_steps_left > 0; }

    // La acción salió: la presión no vuelve a contar.
    void consume() { m_steps_left = 0; }

private:
    // En cuántos pasos vale la presión, con el actual.
    std::uint32_t m_steps_left = 0;
};

} // namespace mz::input
