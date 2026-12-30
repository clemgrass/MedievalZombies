#include "mz/renderer/frame_target.h"

#include "barrier.h"

#include "mz/core/zone.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/check.h"
#include "mz/gpu/device.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <utility>

namespace mz::renderer {
namespace {

// La profundidad se lee y se escribe en dos etapas: antes del fragment shader y, si este puede
// descartar el píxel, después.
constexpr VkPipelineStageFlags2 depth_stages =
    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

constexpr image_use drawn_color{.m_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                .m_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                .m_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};

} // namespace

frame_target frame_target::create(const gpu::device &gpu, gpu::allocator &memory) {
    return {gpu, memory};
}

frame_target::frame_target(const gpu::device &gpu, gpu::allocator &memory)
    : m_device(gpu.handle()), m_functions(gpu.functions()), m_memory(&memory),
      m_color(
          memory.create_image({.m_format = color_format,
                               .m_extent = internal_size,
                               .m_usage = VkImageUsageFlags{VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT} |
                                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT})),
      m_depth(memory.create_image({.m_format = gpu::depth_format,
                                   .m_extent = internal_size,
                                   .m_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT})),
      m_color_view(view_of(m_color.m_handle, color_format, VK_IMAGE_ASPECT_COLOR_BIT)),
      m_depth_view(view_of(m_depth.m_handle, gpu::depth_format, VK_IMAGE_ASPECT_DEPTH_BIT)) {}

frame_target::frame_target(frame_target &&other) noexcept
    : m_device(other.m_device), m_functions(other.m_functions),
      m_memory(std::exchange(other.m_memory, nullptr)), m_color(std::exchange(other.m_color, {})),
      m_depth(std::exchange(other.m_depth, {})),
      m_color_view(std::exchange(other.m_color_view, VK_NULL_HANDLE)),
      m_depth_view(std::exchange(other.m_depth_view, VK_NULL_HANDLE)) {}

frame_target::~frame_target() {
    if (m_memory == nullptr) {
        return;
    }
    m_functions.vkDestroyImageView(m_device, m_depth_view, nullptr);
    m_functions.vkDestroyImageView(m_device, m_color_view, nullptr);
    m_memory->destroy(m_depth);
    m_memory->destroy(m_color);
}

VkImageView frame_target::view_of(VkImage image, VkFormat format, VkImageAspectFlags aspect) const {
    VkImageViewCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    info.image = image;
    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    info.format = format;
    info.subresourceRange.aspectMask = aspect;
    info.subresourceRange.levelCount = 1;
    info.subresourceRange.layerCount = 1;
    VkImageView made = VK_NULL_HANDLE;
    gpu::check_call(m_functions.vkCreateImageView(m_device, &info, nullptr, &made),
                    "vkCreateImageView");
    return made;
}

void frame_target::begin(VkCommandBuffer commands, VkClearColorValue background) const {
    MZ_ZONE();
    // Las dos parten de UNDEFINED: lo del frame anterior no importa, porque empiezan limpias.
    // Pero ese frame puede seguir en la GPU, y hay que esperarlo: el color, a que el blit lo
    // termine de leer (leer no deja nada que hacer visible, así que va sin acceso), y la
    // profundidad, a que termine de escribirse.
    const image_use last_copy{.m_stage = VK_PIPELINE_STAGE_2_BLIT_BIT};
    const image_use last_depth{.m_stage = depth_stages,
                               .m_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    const image_use drawn_depth{.m_stage = depth_stages,
                                .m_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                .m_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    record_barriers(
        m_functions, commands,
        std::array{
            image_barrier(m_color.m_handle, VK_IMAGE_ASPECT_COLOR_BIT, last_copy, drawn_color),
            image_barrier(m_depth.m_handle, VK_IMAGE_ASPECT_DEPTH_BIT, last_depth, drawn_depth)});

    VkRenderingAttachmentInfo color{};
    color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView = m_color_view;
    color.imageLayout = drawn_color.m_layout;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = background;
    VkRenderingAttachmentInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView = m_depth_view;
    depth.imageLayout = drawn_depth.m_layout;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    // Solo sirve mientras se dibuja: después nadie la lee.
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.clearValue.depthStencil = {.depth = 0.0F, .stencil = 0};

    VkRenderingInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering.renderArea.extent = internal_size;
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    m_functions.vkCmdBeginRendering(commands, &rendering);
}

void frame_target::end(VkCommandBuffer commands) const {
    MZ_ZONE();
    m_functions.vkCmdEndRendering(commands);
    const image_use copied{.m_stage = VK_PIPELINE_STAGE_2_BLIT_BIT,
                           .m_access = VK_ACCESS_2_TRANSFER_READ_BIT,
                           .m_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    record_barriers(m_functions, commands,
                    std::array{image_barrier(m_color.m_handle, VK_IMAGE_ASPECT_COLOR_BIT,
                                             drawn_color, copied)});
}

} // namespace mz::renderer
