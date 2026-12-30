#pragma once

// pending_input: los eventos del teclado y del mouse que todavía no usó ningún paso. Cada evento
// va al paso en que pasó, y no al frame en que se leyó: así el mismo gesto da lo mismo a 30 que
// a 144 FPS.
//
//   const std::uint64_t now_ns = platform->now_ns();
//   while (const auto received = platform->poll_event()) {
//       pending.receive(*received, now_ns);
//   }
//   const std::uint32_t steps = clock.advance(now_ns);
//   for (std::uint32_t i = 0; i < steps; ++i) {
//       const step_input &input = pending.take_step(clock.step_end_ns(steps - 1 - i));
//       ...
//   }
//
// Con un frame de 40 ms, que corre dos pasos:
//
//   eventos     a (5 ms)       b (20 ms)       c (38 ms)
//   pasos     |---- 1: a ----|---- 2: b ----|-- c espera al frame siguiente
//             0            16,7           33,3
//
// Un paso recibe todo lo que pasó antes de su final y que ningún otro recibió. Por eso un evento
// que llegó tarde, cuando su paso ya corrió, cae en el primero del frame.
//
// La igualdad entre FPS es exacta para los eventos que llegan antes de que corra su paso. En qué
// paso cae uno que llega tarde depende de cuándo se leyó.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/input/step_input.h"
#include "mz/platform/event.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mz::input {

class pending_input {
public:
    // Un mouse de 8000 Hz da unos 1100 eventos en el frame más largo que se simula entero, de 8
    // pasos.
    static constexpr std::size_t max_events = 2048;

    // Pide a `memory` lugar para max_events, una sola vez.
    explicit pending_input(core::arena &memory);

    // Guarda un evento recién leído. `now_ns` es la hora de la lectura, la misma que recibe el
    // reloj del loop: un evento con una hora posterior cuenta como de ese momento.
    //
    // Ignora lo que no es del teclado ni del mouse, la repetición automática y las teclas y
    // botones unknown.
    //
    // Nunca falla ni pierde nada. Si no cabe, lo que sigue se suma aparte y llega todo junto a un
    // mismo paso, después de lo que ya estaba guardado.
    void receive(const platform::event &received, std::uint64_t now_ns);

    // Lo que le toca al paso que termina en `step_end_ns`; lo que pasó justo en ese instante es
    // del siguiente. Se llama una vez por paso, en orden. La referencia vale hasta la próxima
    // llamada.
    [[nodiscard]] const step_input &take_step(std::uint64_t step_end_ns);

private:
    // Lo último que se recibió de un botón, lo haya usado un paso o no.
    struct last_received {
        std::uint64_t m_at_ns = 0;
        bool m_down = false;
    };

    core::fixed_vector<platform::event> m_events;
    std::array<last_received, button_count> m_last{};
    step_input m_step;

    // La hora más tardía de todo lo recibido.
    std::uint64_t m_latest_ns = 0;
    // Lo que no cupo en m_events. Mientras espera, todo lo nuevo se suma aquí: así nada se
    // adelanta a lo que llegó antes.
    step_input m_overflow;
    std::uint64_t m_overflow_at_ns = 0;
    bool m_overflowed = false;
};

} // namespace mz::input
