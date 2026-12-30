#pragma once

// La correspondencia entre las teclas y los botones propios y los códigos de SDL. Solo para
// los .cpp de platform: nombra tipos de SDL.

#include "mz/platform/key.h"

#include <SDL3/SDL_scancode.h>

#include <cstdint>

namespace mz::platform::detail {

// key::unknown si el engine no nombra esa tecla.
[[nodiscard]] key key_from(SDL_Scancode scancode);
[[nodiscard]] SDL_Scancode scancode_of(key which);

// `sdl_button` es uno de los SDL_BUTTON_*. mouse_button::unknown si el engine no lo nombra.
[[nodiscard]] mouse_button mouse_button_from(std::uint8_t sdl_button);

} // namespace mz::platform::detail
