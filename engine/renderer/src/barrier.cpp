#include "barrier.h"

#include "mz/gpu/functions.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>

namespace mz::renderer {

VkImageMemoryBarrier2 image_barrier(VkImage image, VkImageAspectFlags aspect,
                                    const image_use &before, const image_use &after) {
    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = before.m_stage;
    barrier.srcAccessMask = before.m_access;
    barrier.oldLayout = before.m_layout;
    barrier.dstStageMask = after.m_stage;
    barrier.dstAccessMask = after.m_access;
    barrier.newLayout = after.m_layout;
    // La misma cola antes y después: la imagen no cambia de dueño.
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = aspect;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;
    return barrier;
}

void record_barriers(const gpu::device_functions &vk, VkCommandBuffer commands,
                     std::span<const VkImageMemoryBarrier2> barriers) {
    VkDependencyInfo dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.imageMemoryBarrierCount = static_cast<std::uint32_t>(barriers.size());
    dependency.pImageMemoryBarriers = barriers.data();
    vk.vkCmdPipelineBarrier2(commands, &dependency);
}

} // namespace mz::renderer
