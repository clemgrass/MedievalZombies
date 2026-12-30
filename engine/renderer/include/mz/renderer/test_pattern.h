#pragma once

// test_pattern: un tablero de ajedrez con casillas de un píxel, para revisar cómo se agranda la
// imagen. Es lo que muestra el juego hasta que haya una malla que dibujar.
//
//   const test_pattern pattern = test_pattern::create(*gpu, vertex_spirv, fragment_spirv);
//   scene.begin(commands, background);
//   pattern.record(commands);
//   scene.end(commands);
//
// Recibe los shaders ya compilados: de dónde salen lo decide quien lo crea.
//
// Solo se mueve, nunca se copia. Se destruye antes que el dispositivo, con la GPU detenida.

#include "mz/gpu/device.h"
#include "mz/gpu/functions.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>

namespace mz::renderer {

class test_pattern {
public:
    // `vertex` es shaders/fullscreen.vert, y `fragment`, shaders/checkerboard.frag, en SPIR-V.
    [[nodiscard]] static test_pattern create(const gpu::device &gpu,
                                             std::span<const std::uint32_t> vertex,
                                             std::span<const std::uint32_t> fragment);

    test_pattern(const test_pattern &) = delete;
    test_pattern &operator=(const test_pattern &) = delete;
    // Mover deja el origen vacío: su destructor no destruye nada.
    test_pattern(test_pattern &&other) noexcept;
    test_pattern &operator=(test_pattern &&) = delete;
    ~test_pattern();

    // Entre begin() y end() de un frame_target.
    void record(VkCommandBuffer commands) const;

private:
    explicit test_pattern(const gpu::device &gpu);

    VkDevice m_device = VK_NULL_HANDLE;
    gpu::device_functions m_functions;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
};

} // namespace mz::renderer
