#pragma once

// Crear los pipelines que dibujan en un frame_target. Todos comparten el tamaño de la imagen, sus
// formatos y qué cara de un triángulo es la de afuera; lo que cambia va en pipeline_info.

#include "mz/gpu/functions.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>

namespace mz::renderer {

struct pipeline_info {
    // En SPIR-V.
    std::span<const std::uint32_t> m_vertex;
    std::span<const std::uint32_t> m_fragment;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    // Cómo se leen los vértices. Vacíos, el vertex shader no lee ninguno.
    std::span<const VkVertexInputBindingDescription> m_buffers;
    std::span<const VkVertexInputAttributeDescription> m_attributes;
    // Si lo que ya está dibujado más cerca lo tapa, y si él tapa a lo que venga después.
    bool m_uses_depth = false;
};

// Compila los shaders para la GPU: es lento, y va al arrancar.
[[nodiscard]] VkPipeline create_pipeline(VkDevice device, const gpu::device_functions &vk,
                                         const pipeline_info &wanted);

} // namespace mz::renderer
