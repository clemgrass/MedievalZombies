#include "pipeline.h"

#include "mz/gpu/allocator.h"
#include "mz/gpu/check.h"
#include "mz/gpu/functions.h"
#include "mz/renderer/frame_target.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cstdint>
#include <span>

namespace mz::renderer {
namespace {

VkShaderModule module_of(VkDevice device, const gpu::device_functions &vk,
                         std::span<const std::uint32_t> spirv) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = spirv.size_bytes();
    info.pCode = spirv.data();
    VkShaderModule code = VK_NULL_HANDLE;
    gpu::check_call(vk.vkCreateShaderModule(device, &info, nullptr, &code), "vkCreateShaderModule");
    return code;
}

VkPipelineShaderStageCreateInfo stage(VkShaderStageFlagBits which, VkShaderModule code) {
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization): stage se llena abajo.
    VkPipelineShaderStageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage = which;
    info.module = code;
    info.pName = "main";
    return info;
}

} // namespace

VkPipeline create_pipeline(VkDevice device, const gpu::device_functions &vk,
                           const pipeline_info &wanted) {
    const VkShaderModule vertex_code = module_of(device, vk, wanted.m_vertex);
    const VkShaderModule fragment_code = module_of(device, vk, wanted.m_fragment);
    const std::array stages{stage(VK_SHADER_STAGE_VERTEX_BIT, vertex_code),
                            stage(VK_SHADER_STAGE_FRAGMENT_BIT, fragment_code)};

    VkPipelineVertexInputStateCreateInfo vertices{};
    vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertices.vertexBindingDescriptionCount = static_cast<std::uint32_t>(wanted.m_buffers.size());
    vertices.pVertexBindingDescriptions = wanted.m_buffers.data();
    vertices.vertexAttributeDescriptionCount =
        static_cast<std::uint32_t>(wanted.m_attributes.size());
    vertices.pVertexAttributeDescriptions = wanted.m_attributes.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    // Fijo en el pipeline: la imagen del juego siempre mide lo mismo, aunque la ventana cambie.
    const VkViewport whole{.x = 0.0F,
                           .y = 0.0F,
                           .width = static_cast<float>(internal_size.width),
                           .height = static_cast<float>(internal_size.height),
                           .minDepth = 0.0F,
                           .maxDepth = 1.0F};
    const VkRect2D scissor{.offset = {.x = 0, .y = 0}, .extent = internal_size};
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.pViewports = &whole;
    viewport.scissorCount = 1;
    viewport.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    // Los triángulos son antihorarios vistos desde afuera, y en la imagen también: la proyección
    // ya voltea la Y (mz/core/projection.h). Al revés, se verían las caras de adentro con la misma
    // silueta.
    raster.cullMode = VK_CULL_MODE_BACK_BIT;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0F;
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization): las muestras, abajo.
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = wanted.m_uses_depth ? VK_TRUE : VK_FALSE;
    depth.depthWriteEnable = depth.depthTestEnable;
    // Reverse-Z: lo más cercano tiene la profundidad mayor. frame_target la limpia a 0.
    depth.depthCompareOp = VK_COMPARE_OP_GREATER;

    VkPipelineColorBlendAttachmentState opaque{};
    opaque.colorWriteMask = VkColorComponentFlags{VK_COLOR_COMPONENT_R_BIT} |
                            VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                            VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &opaque;

    // Con dynamic rendering, el pipeline solo necesita los formatos de lo que se dibuja.
    VkPipelineRenderingCreateInfo formats{};
    formats.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    formats.colorAttachmentCount = 1;
    formats.pColorAttachmentFormats = &color_format;
    formats.depthAttachmentFormat = gpu::depth_format;

    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.pNext = &formats;
    info.stageCount = static_cast<std::uint32_t>(stages.size());
    info.pStages = stages.data();
    info.pVertexInputState = &vertices;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend;
    info.layout = wanted.m_layout;
    VkPipeline made = VK_NULL_HANDLE;
    gpu::check_call(vk.vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &made),
                    "vkCreateGraphicsPipelines");

    // El pipeline ya tiene el código compilado para la GPU.
    vk.vkDestroyShaderModule(device, fragment_code, nullptr);
    vk.vkDestroyShaderModule(device, vertex_code, nullptr);
    return made;
}

} // namespace mz::renderer
