#pragma once

// Los shaders del juego, compilados a SPIR-V y metidos en el ejecutable por el build
// (mz_embed_shaders, en cmake/mz_shaders.cmake). Hay una función por cada uno.
// TODO(#195): van a venir del cargador.

#include <cstdint>
#include <span>

namespace mz::game {

// shaders/fullscreen.vert
[[nodiscard]] std::span<const std::uint32_t> fullscreen_vert();
// shaders/checkerboard.frag
[[nodiscard]] std::span<const std::uint32_t> checkerboard_frag();

} // namespace mz::game
