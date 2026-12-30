#include "mz/renderer/test_pattern.h"

#include "mz/gpu/allocator.h"
#include "mz/gpu/check.h"
#include "mz/gpu/device.h"
#include "mz/renderer/frame_target.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cstdint>
#include <span>
#include <utility>

namespace mz::renderer {
namespace {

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

test_pattern::test_pattern(const gpu::device &gpu)
    : m_device(gpu.handle()), m_functions(gpu.functions()) {}

test_pattern test_pattern::create(const gpu::device &gpu, std::span<const std::uint32_t> vertex,
                                  std::span<const std::uint32_t> fragment) {
    test_pattern made{gpu};
    const gpu::device_functions &vk = made.m_functions;
    const auto module_of = [&](std::span<const std::uint32_t> spirv) {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = spirv.size_bytes();
        info.pCode = spirv.data();
        VkShaderModule code = VK_NULL_HANDLE;
        gpu::check_call(vk.vkCreateShaderModule(made.m_device, &info, nullptr, &code),
                        "vkCreateShaderModule");
        return code;
    };
    const VkShaderModule vertex_code = module_of(vertex);
    const VkShaderModule fragment_code = module_of(fragment);
    const std::array stages{stage(VK_SHADER_STAGE_VERTEX_BIT, vertex_code),
                            stage(VK_SHADER_STAGE_FRAGMENT_BIT, fragment_code)};

    // Los shaders no leen nada: ni vértices, ni texturas, ni constantes.
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    gpu::check_call(vk.vkCreatePipelineLayout(made.m_device, &layout, nullptr, &made.m_layout),
                    "vkCreatePipelineLayout");
    VkPipelineVertexInputStateCreateInfo vertices{};
    vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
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
    // La misma convención que las mallas: el triángulo de fullscreen.vert queda de frente.
    raster.cullMode = VK_CULL_MODE_BACK_BIT;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0F;
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization): las muestras, abajo.
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    // La profundidad está, pero el patrón no la mira ni la escribe.
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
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
    info.layout = made.m_layout;
    gpu::check_call(vk.vkCreateGraphicsPipelines(made.m_device, VK_NULL_HANDLE, 1, &info, nullptr,
                                                 &made.m_pipeline),
                    "vkCreateGraphicsPipelines");

    // El pipeline ya tiene el código compilado para la GPU.
    vk.vkDestroyShaderModule(made.m_device, fragment_code, nullptr);
    vk.vkDestroyShaderModule(made.m_device, vertex_code, nullptr);
    return made;
}

test_pattern::test_pattern(test_pattern &&other) noexcept
    : m_device(std::exchange(other.m_device, VK_NULL_HANDLE)), m_functions(other.m_functions),
      m_layout(std::exchange(other.m_layout, VK_NULL_HANDLE)),
      m_pipeline(std::exchange(other.m_pipeline, VK_NULL_HANDLE)) {}

test_pattern::~test_pattern() {
    if (m_device == VK_NULL_HANDLE) {
        return;
    }
    m_functions.vkDestroyPipeline(m_device, m_pipeline, nullptr);
    m_functions.vkDestroyPipelineLayout(m_device, m_layout, nullptr);
}

void test_pattern::record(VkCommandBuffer commands) const {
    m_functions.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
    m_functions.vkCmdDraw(commands, 3, 1, 0, 0);
}

} // namespace mz::renderer
