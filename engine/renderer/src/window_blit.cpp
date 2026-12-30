#include "mz/renderer/window_blit.h"

#include "barrier.h"

#include "mz/core/zone.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/functions.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/placement.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cstdint>
#include <span>

namespace mz::renderer {
namespace {

// Las dos esquinas de un rectángulo, como las pide el blit.
void set_corners(std::span<VkOffset3D, 2> corners, const VkRect2D &rect) {
    corners[0] = {.x = rect.offset.x, .y = rect.offset.y, .z = 0};
    corners[1] = {.x = rect.offset.x + static_cast<std::int32_t>(rect.extent.width),
                  .y = rect.offset.y + static_cast<std::int32_t>(rect.extent.height),
                  .z = 1};
}

} // namespace

void record_blit(const gpu::device &gpu, const gpu::frame &current, const frame_target &scene) {
    MZ_ZONE();
    const gpu::device_functions &vk = gpu.functions();
    const VkCommandBuffer commands = current.m_commands;
    const placement placed = place_image(internal_size, current.m_extent);
    constexpr VkImageLayout writable = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    const auto window_barrier = [&](const image_use &before, const image_use &after) {
        record_barriers(
            vk, commands,
            std::array{image_barrier(current.m_image, VK_IMAGE_ASPECT_COLOR_BIT, before, after)});
    };

    // De UNDEFINED: entre el clear y el blit se escribe entera. El origen son las etapas en las
    // que el envío espera la imagen adquirida: así la barrera queda encadenada a esa espera, y el
    // cambio de layout no ocurre mientras la pantalla todavía la lee. Sin acceso de origen: la
    // presentación no escribió nada.
    window_barrier({.m_stage = blit_waits_image_at}, {.m_stage = blit_waits_image_at,
                                                      .m_access = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                                      .m_layout = writable});

    const image_use copied{.m_stage = VK_PIPELINE_STAGE_2_BLIT_BIT,
                           .m_access = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                           .m_layout = writable};
    if (!covers(placed, current.m_extent)) {
        constexpr VkClearColorValue black{{0.0F, 0.0F, 0.0F, 1.0F}};
        VkImageSubresourceRange whole{};
        whole.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        whole.levelCount = 1;
        whole.layerCount = 1;
        vk.vkCmdClearColorImage(commands, current.m_image, writable, &black, 1, &whole);
        window_barrier({.m_stage = VK_PIPELINE_STAGE_2_CLEAR_BIT,
                        .m_access = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                        .m_layout = writable},
                       copied);
    }

    VkImageBlit2 region{};
    region.sType = VK_STRUCTURE_TYPE_IMAGE_BLIT_2;
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.layerCount = 1;
    region.dstSubresource = region.srcSubresource;
    set_corners(region.srcOffsets, placed.m_source);
    set_corners(region.dstOffsets, placed.m_target);
    VkBlitImageInfo2 blit{};
    blit.sType = VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2;
    blit.srcImage = scene.color();
    blit.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    blit.dstImage = current.m_image;
    blit.dstImageLayout = writable;
    blit.regionCount = 1;
    blit.pRegions = &region;
    blit.filter = VK_FILTER_NEAREST;
    vk.vkCmdBlitImage2(commands, &blit);

    // Sin etapa ni acceso de destino: la presentación no es una etapa de la GPU. La ordena el
    // semáforo de render terminado, que el envío señala después de esta barrera.
    window_barrier(copied, {.m_layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR});
}

} // namespace mz::renderer
