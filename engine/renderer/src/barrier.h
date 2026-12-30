#pragma once

// Las barreras de synchronization2 sobre una imagen: ordenan lo que la tocó antes con lo que la
// toca después, y cambian su layout.
//
//   record_barriers(vk, commands, std::array{
//       image_barrier(color, VK_IMAGE_ASPECT_COLOR_BIT, drawn, copied)});

#include "mz/gpu/functions.h"

#include <vulkan/vulkan_core.h>

#include <span>

namespace mz::renderer {

// Un lado de la barrera: en qué etapa se usa la imagen, cómo, y en qué layout está.
struct image_use {
    VkPipelineStageFlags2 m_stage = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 m_access = VK_ACCESS_2_NONE;
    VkImageLayout m_layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

// Sobre la imagen entera. `before` en UNDEFINED descarta lo que tenía.
[[nodiscard]] VkImageMemoryBarrier2 image_barrier(VkImage image, VkImageAspectFlags aspect,
                                                  const image_use &before, const image_use &after);

void record_barriers(const gpu::device_functions &vk, VkCommandBuffer commands,
                     std::span<const VkImageMemoryBarrier2> barriers);

} // namespace mz::renderer
