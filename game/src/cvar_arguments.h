#pragma once

// --cvar nombre=valor: cambia una CVar al arrancar, las veces que haga falta.
//
//   ./build/debug/game/game --cvar game.orbit_radius=2 --cvar game.piece_speed=3
//
// Solo en los builds de desarrollo. En release las CVars son constantes y los argumentos no se
// leen.

#include <span>

namespace mz::game {

#if MZ_CVARS

// Con un argumento equivocado escribe en stderr qué pasó y da false. El juego no arranca así: quien
// lo abrió creería estar probando un valor que nunca se aplicó.
[[nodiscard]] bool apply_cvars(std::span<const char *const> arguments);

#else

[[nodiscard]] constexpr bool apply_cvars(std::span<const char *const> /*arguments*/) {
    return true;
}

#endif

} // namespace mz::game
