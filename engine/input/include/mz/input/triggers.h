#pragma once

// triggers: cuándo cuenta un botón, si no es apenas se aprieta. Cada uno recibe el botón de un
// paso y devuelve otro, con las mismas reglas: quien lo lee no sabe si hubo un disparador.
//
//                    lo que hace la mano        lo que sale
//   hold_trigger     mantener N pasos           una presión, al cumplirse
//   toggle_trigger   tocar, y volver a tocar    apretado, y después suelto
//   repeat_trigger   mantener                   una presión cada N pasos
//
// Cuentan pasos y no milisegundos: así el mismo gesto da lo mismo a cualquier FPS.
//
// cancel() los deja como al principio, sin contar una suelta. Es para cuando el juego deja de
// escuchar el botón, que no es lo mismo que soltarlo.

#include "mz/input/step_input.h"

#include <cstdint>

namespace mz::input {

// Para lo que no tiene que pasar por accidente, como saltar una cinemática.
class hold_trigger {
public:
    // Una vez por paso. El paso en que baja no cuenta, porque pudo bajar al final: así nunca se
    // cumple antes de tiempo. `steps` es al menos 1.
    [[nodiscard]] button_state step(const button_state &button, std::uint32_t steps);

    void cancel() { *this = {}; }

private:
    std::uint32_t m_held_steps = 0;
    bool m_done = false;
};

// Para quien no puede mantener un botón apretado mucho tiempo.
class toggle_trigger {
public:
    [[nodiscard]] button_state step(const button_state &button);

    void cancel() { *this = {}; }

private:
    bool m_on = false;
};

// Para quien no puede presionar rápido muchas veces: mantener da las mismas presiones que tocar
// una y otra vez. Tocar sigue sirviendo.
class repeat_trigger {
public:
    // Una vez por paso. `interval` es cada cuántos pasos presiona de nuevo, al menos 1.
    [[nodiscard]] button_state step(const button_state &button, std::uint32_t interval);

    void cancel() { *this = {}; }

private:
    std::uint32_t m_held_steps = 0;
};

} // namespace mz::input
