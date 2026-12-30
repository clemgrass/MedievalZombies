#pragma once

// La traza del input: con MZ_INPUT_TRACE=1 en el entorno, el juego captura el mouse y escribe
// en stdout cada evento que entrega platform. Es para probar a mano lo que un test no puede:
// un mouse de verdad y otra distribución de teclado.
//
//   MZ_INPUT_TRACE=1 ./build/debug/game/game
//
// Solo en los builds de desarrollo. En Release las funciones quedan vacías: el juego nunca
// escribe lo que se teclea. Se borra cuando exista el panel de input, que muestra lo mismo.

#include "mz/platform/context.h"
#include "mz/platform/event.h"

namespace mz::game {

#if MZ_INPUT_TRACE

[[nodiscard]] bool input_trace_requested();

// Una línea por evento: su hora, cuánto hacía que había pasado al leerlo, y qué fue.
void trace_event(const platform::context &platform, const platform::event &received);

#else

[[nodiscard]] constexpr bool input_trace_requested() { return false; }
inline void trace_event(const platform::context & /*platform*/,
                        const platform::event & /*received*/) {}

#endif

} // namespace mz::game
