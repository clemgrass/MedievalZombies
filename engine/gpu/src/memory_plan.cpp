#include "mz/gpu/memory_plan.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <optional>

namespace mz::gpu {
namespace {

constexpr VkMemoryPropertyFlags local = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
// COHERENT: lo que escribe la CPU le llega a la GPU sin vkFlushMappedMemoryRanges.
constexpr VkMemoryPropertyFlags writable =
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

// El primer tipo entre los admitidos con todas las banderas pedidas y, si se da, en ese heap.
//
// Alcanza con el primero: la especificación pone un tipo antes que cualquier otro que tenga sus
// mismas banderas y alguna más. Así, al pedir memoria visible, el que tiene además HOST_CACHED
// (sirve para leer desde la CPU, y aquí solo se escribe) queda después.
std::optional<std::uint32_t> first_type(const VkPhysicalDeviceMemoryProperties &memory,
                                        std::uint32_t allowed, VkMemoryPropertyFlags flags,
                                        std::optional<std::uint32_t> heap = std::nullopt) {
    for (std::uint32_t type = 0; type < memory.memoryTypeCount; ++type) {
        const VkMemoryType &each = memory.memoryTypes[type];
        const bool is_allowed = (allowed & (std::uint32_t{1} << type)) != 0;
        const bool has_flags = (each.propertyFlags & flags) == flags;
        if (is_allowed && has_flags && heap.value_or(each.heapIndex) == each.heapIndex) {
            return type;
        }
    }
    return std::nullopt;
}

// La memoria principal de la GPU: el heap más grande entre los que tienen un tipo local
// admitido, y el primero de esos tipos.
struct main_memory {
    std::uint32_t m_heap = 0;
    std::uint32_t m_type = 0;
};

std::optional<main_memory> find_main_memory(const VkPhysicalDeviceMemoryProperties &memory,
                                            std::uint32_t allowed) {
    std::optional<main_memory> largest;
    for (std::uint32_t heap = 0; heap < memory.memoryHeapCount; ++heap) {
        const std::optional<std::uint32_t> type = first_type(memory, allowed, local, heap);
        if (!type) {
            continue;
        }
        if (!largest || memory.memoryHeaps[heap].size > memory.memoryHeaps[largest->m_heap].size) {
            largest = main_memory{.m_heap = heap, .m_type = *type};
        }
    }
    return largest;
}

} // namespace

std::optional<memory_plan> plan_memory(const VkPhysicalDeviceMemoryProperties &memory,
                                       const memory_needs &needs, route_request request) {
    const std::optional<main_memory> main = find_main_memory(memory, needs.m_block_types);
    if (!main) {
        return std::nullopt;
    }

    if (request == route_request::automatic) {
        if (const std::optional<std::uint32_t> visible =
                first_type(memory, needs.m_block_types & needs.m_upload_types, local | writable,
                           main->m_heap)) {
            return memory_plan{.m_route = upload_route::direct,
                               .m_block_type = *visible,
                               .m_upload_type = *visible};
        }
    }

    const std::optional<std::uint32_t> upload = first_type(memory, needs.m_upload_types, writable);
    if (!upload) {
        return std::nullopt;
    }
    return memory_plan{
        .m_route = upload_route::staging, .m_block_type = main->m_type, .m_upload_type = *upload};
}

} // namespace mz::gpu
