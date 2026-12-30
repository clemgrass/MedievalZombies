#include "mz/renderer/test_pattern.h"

#include "pipeline.h"

#include "mz/gpu/check.h"
#include "mz/gpu/device.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>
#include <utility>

namespace mz::renderer {

test_pattern::test_pattern(const gpu::device &gpu)
    : m_device(gpu.handle()), m_functions(gpu.functions()) {}

test_pattern test_pattern::create(const gpu::device &gpu, std::span<const std::uint32_t> vertex,
                                  std::span<const std::uint32_t> fragment) {
    test_pattern made{gpu};
    // Los shaders no leen nada: ni vértices, ni texturas, ni constantes. La profundidad está,
    // pero el patrón no la mira ni la escribe.
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    gpu::check_call(
        made.m_functions.vkCreatePipelineLayout(made.m_device, &layout, nullptr, &made.m_layout),
        "vkCreatePipelineLayout");
    made.m_pipeline = create_pipeline(made.m_device, made.m_functions,
                                      {.m_vertex = vertex,
                                       .m_fragment = fragment,
                                       .m_layout = made.m_layout,
                                       .m_buffers = {},
                                       .m_attributes = {}});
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
