#include "mz/gpu/block_space.h"

#include "mz/core/assert.h"
#include "mz/core/offset_allocator.h"

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstdint>
#include <optional>

namespace mz::gpu {

core::allocation block_space::place(const VkMemoryRequirements &needs, resource_kind kind) {
    const std::optional<core::allocation> taken = find_place(needs, kind);
    MZ_CHECK(taken.has_value(),
             "bloque de la GPU \"{}\" sin lugar: pide {} bytes (alineación {}), usa {} de {}, "
             "pico {}, con {} de {} recursos",
             name(), needs.size, needs.alignment, used(), capacity(), peak(), resource_count(),
             m_max_resources);
    return *taken;
}

std::optional<core::allocation> block_space::find_place(const VkMemoryRequirements &needs,
                                                        resource_kind kind) {
    // Con la granularidad en los dos extremos, una imagen ocupa páginas enteras.
    const VkDeviceSize page = kind == resource_kind::image ? m_granularity : 1;
    const VkDeviceSize size = (needs.size + page - 1) & ~(page - 1);
    const VkDeviceSize alignment = std::max(needs.alignment, page);

    // Vulkan mide en 64 bits y el reparto, en 32. Lo que pasa de la capacidad se rechaza antes
    // de convertir: recortado a 32 bits parecería chico.
    if (size > capacity() || alignment > capacity()) {
        return std::nullopt;
    }
    const auto taken =
        m_offsets.allocate(static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(alignment));
    if (!taken) {
        return std::nullopt;
    }
    return taken.value();
}

} // namespace mz::gpu
