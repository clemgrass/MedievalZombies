#pragma once

// Los shaders del juego, compilados a SPIR-V y metidos en el ejecutable por el build
// (mz_embed_shaders, en cmake/mz_shaders.cmake). Hay una función por cada uno.
// TODO(#195): van a venir del cargador.

#include <cstdint>
#include <span>

namespace mz::game {

// shaders/mesh.vert
[[nodiscard]] std::span<const std::uint32_t> mesh_vert();
// shaders/mesh.frag
[[nodiscard]] std::span<const std::uint32_t> mesh_frag();

} // namespace mz::game
