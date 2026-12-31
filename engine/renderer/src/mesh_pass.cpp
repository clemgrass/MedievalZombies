#include "mz/renderer/mesh_pass.h"

#include "pipeline.h"

#include "mz/core/assert.h"
#include "mz/core/mat.h"
#include "mz/core/mesh_format.h"
#include "mz/core/zone.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/check.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_ring.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace mz::renderer {
namespace {

// Lo que lee shaders/mesh.vert, con los mismos layouts.
struct camera_data {
    core::mat4 m_view_projection;
};
struct object_data {
    core::mat4 m_transform;
};
static_assert(sizeof(camera_data) == 64);
static_assert(offsetof(camera_data, m_view_projection) == 0);
static_assert(sizeof(object_data) == 64);
static_assert(offsetof(object_data, m_transform) == 0);

constexpr VkDeviceSize objects_size = sizeof(object_data) * mesh_pass::max_objects;

// La UV del vértice queda sin declarar hasta que haya texturas.
constexpr VkVertexInputBindingDescription vertex_buffer{
    .binding = 0, .stride = sizeof(core::mesh_vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX};
constexpr std::array vertex_attributes{
    VkVertexInputAttributeDescription{.location = 0,
                                      .binding = 0,
                                      .format = VK_FORMAT_R32G32B32_SFLOAT,
                                      .offset = offsetof(core::mesh_vertex, m_position)},
    VkVertexInputAttributeDescription{.location = 1,
                                      .binding = 0,
                                      .format = VK_FORMAT_R32G32B32_SFLOAT,
                                      .offset = offsetof(core::mesh_vertex, m_normal)}};

constexpr std::array descriptor_types{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
                                      VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC};

} // namespace

mesh_pass::mesh_pass(const gpu::device &gpu)
    : m_device(gpu.handle()), m_functions(gpu.functions()) {}

mesh_pass mesh_pass::create(const gpu::device &gpu, const gpu::allocator &memory,
                            std::span<const std::uint32_t> vertex,
                            std::span<const std::uint32_t> fragment) {
    mesh_pass made{gpu};
    made.create_descriptors(memory.frame_memory().m_handle);

    const VkPushConstantRange object_index{
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT, .offset = 0, .size = sizeof(std::uint32_t)};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &made.m_set_layout;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &object_index;
    gpu::check_call(
        made.m_functions.vkCreatePipelineLayout(made.m_device, &layout, nullptr, &made.m_layout),
        "vkCreatePipelineLayout");
    made.m_pipeline = create_pipeline(made.m_device, made.m_functions,
                                      {.m_vertex = vertex,
                                       .m_fragment = fragment,
                                       .m_layout = made.m_layout,
                                       .m_buffers = {&vertex_buffer, 1},
                                       .m_attributes = vertex_attributes,
                                       .m_uses_depth = true});
    return made;
}

// El binding 0 es la cámara, y el 1, los objetos.
void mesh_pass::create_descriptors(VkBuffer frame_memory) {
    std::array<VkDescriptorSetLayoutBinding, descriptor_types.size()> bindings{};
    std::array<VkDescriptorPoolSize, descriptor_types.size()> sizes{};
    for (std::uint32_t i = 0; i < descriptor_types.size(); ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = descriptor_types[i];
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        sizes[i] = {.type = descriptor_types[i], .descriptorCount = 1};
    }
    VkDescriptorSetLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout.bindingCount = static_cast<std::uint32_t>(bindings.size());
    layout.pBindings = bindings.data();
    gpu::check_call(
        m_functions.vkCreateDescriptorSetLayout(m_device, &layout, nullptr, &m_set_layout),
        "vkCreateDescriptorSetLayout");

    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = 1;
    pool.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
    pool.pPoolSizes = sizes.data();
    gpu::check_call(m_functions.vkCreateDescriptorPool(m_device, &pool, nullptr, &m_pool),
                    "vkCreateDescriptorPool");
    VkDescriptorSetAllocateInfo wanted{};
    wanted.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    wanted.descriptorPool = m_pool;
    wanted.descriptorSetCount = 1;
    wanted.pSetLayouts = &m_set_layout;
    gpu::check_call(m_functions.vkAllocateDescriptorSets(m_device, &wanted, &m_set),
                    "vkAllocateDescriptorSets");

    // Desde el comienzo del buffer: record() suma dónde quedó cada cosa en su frame.
    const std::array ranges{
        VkDescriptorBufferInfo{.buffer = frame_memory, .offset = 0, .range = sizeof(camera_data)},
        VkDescriptorBufferInfo{.buffer = frame_memory, .offset = 0, .range = objects_size}};
    std::array<VkWriteDescriptorSet, descriptor_types.size()> writes{};
    for (std::uint32_t i = 0; i < descriptor_types.size(); ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = descriptor_types[i];
        writes[i].pBufferInfo = &ranges[i];
    }
    m_functions.vkUpdateDescriptorSets(m_device, static_cast<std::uint32_t>(writes.size()),
                                       writes.data(), 0, nullptr);
}

mesh_pass::mesh_pass(mesh_pass &&other) noexcept
    : m_device(std::exchange(other.m_device, VK_NULL_HANDLE)), m_functions(other.m_functions),
      m_set_layout(std::exchange(other.m_set_layout, VK_NULL_HANDLE)),
      m_pool(std::exchange(other.m_pool, VK_NULL_HANDLE)),
      m_set(std::exchange(other.m_set, VK_NULL_HANDLE)),
      m_layout(std::exchange(other.m_layout, VK_NULL_HANDLE)),
      m_pipeline(std::exchange(other.m_pipeline, VK_NULL_HANDLE)) {}

mesh_pass::~mesh_pass() {
    if (m_device == VK_NULL_HANDLE) {
        return;
    }
    m_functions.vkDestroyPipeline(m_device, m_pipeline, nullptr);
    m_functions.vkDestroyPipelineLayout(m_device, m_layout, nullptr);
    m_functions.vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    m_functions.vkDestroyDescriptorSetLayout(m_device, m_set_layout, nullptr);
}

void mesh_pass::record(VkCommandBuffer commands, gpu::frame_ring &ring,
                       const core::mat4 &view_projection,
                       std::span<const mesh_instance> objects) const {
    MZ_ZONE();
    MZ_CHECK(objects.size() <= max_objects, "{} objetos en un frame, y caben {}", objects.size(),
             max_objects);

    const camera_data camera{.m_view_projection = view_projection};
    const gpu::buffer_range camera_place = ring.allocate(sizeof(camera));
    std::memcpy(camera_place.m_mapped, &camera, sizeof(camera));
    // El tramo entero, aunque haya menos objetos: offset más tamaño no puede pasar del buffer.
    const gpu::buffer_range objects_place = ring.allocate(objects_size);
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const object_data object{.m_transform = objects[i].m_transform};
        std::memcpy(objects_place.m_mapped + (i * sizeof(object)), &object, sizeof(object));
    }

    m_functions.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
    const std::array offsets{static_cast<std::uint32_t>(camera_place.m_offset),
                             static_cast<std::uint32_t>(objects_place.m_offset)};
    m_functions.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 0, 1,
                                        &m_set, static_cast<std::uint32_t>(offsets.size()),
                                        offsets.data());
    // Dibuja `count` índices de `indices`, desde `first_byte`, sobre los vértices con que empieza
    // `vertices`.
    const auto draw = [&](const gpu::buffer_range &vertices, const gpu::buffer_range &indices,
                          VkDeviceSize first_byte, VkIndexType type, std::uint32_t count) {
        m_functions.vkCmdBindVertexBuffers(commands, 0, 1, &vertices.m_handle, &vertices.m_offset);
        m_functions.vkCmdBindIndexBuffer(commands, indices.m_handle, indices.m_offset + first_byte,
                                         type);
        m_functions.vkCmdDrawIndexed(commands, count, 1, 0, 0, 0);
    };
    for (std::uint32_t i = 0; i < objects.size(); ++i) {
        // Las dos llamadas de un pedazo son el mismo objeto.
        m_functions.vkCmdPushConstants(commands, m_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(i),
                                       &i);
        const static_mesh &mesh = *objects[i].m_mesh;
        const piece_mesh *const piece = objects[i].m_piece;
        if (piece == nullptr) {
            draw(mesh.m_vertices.m_range, mesh.m_indices.m_range, 0, VK_INDEX_TYPE_UINT32,
                 mesh.m_index_count);
            continue;
        }
        const gpu::buffer_range &own = piece->m_memory.m_range;
        if (piece->m_model_index_count != 0) {
            draw(mesh.m_vertices.m_range, own, piece->m_model_indices_offset, VK_INDEX_TYPE_UINT16,
                 piece->m_model_index_count);
        }
        if (piece->m_index_count != 0) {
            draw(own, own, piece->m_indices_offset, VK_INDEX_TYPE_UINT16, piece->m_index_count);
        }
    }
}

} // namespace mz::renderer
