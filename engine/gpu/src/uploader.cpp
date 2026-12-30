#include "mz/gpu/uploader.h"

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/zone.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace mz::gpu {

uploader::uploader(const device &gpu, core::arena &memory, const buffer_range &staging,
                   std::uint32_t max_copies)
    : m_copy_buffer(gpu.functions().vkCmdCopyBuffer),
      m_pipeline_barrier(gpu.functions().vkCmdPipelineBarrier2), m_staging(staging),
      m_pending(memory, max_copies, "subidas a la GPU") {}

void uploader::upload(const buffer_range &target, VkDeviceSize offset,
                      std::span<const std::byte> data) {
    MZ_ASSERT(!data.empty(), "subida a la GPU de 0 bytes");
    MZ_CHECK(offset <= target.m_size && data.size() <= target.m_size - offset,
             "subida a la GPU fuera de su tramo: {} bytes desde {}, y el tramo mide {}",
             data.size(), offset, target.m_size);

    if (target.m_mapped != nullptr) {
        // Sin barrera: enviar comandos a la cola ya le muestra a la GPU todo lo que la CPU
        // escribió antes en memoria coherente.
        std::memcpy(target.m_mapped + offset, data.data(), data.size());
        return;
    }

    MZ_CHECK(data.size() <= m_staging.m_size - m_used,
             "staging de la GPU lleno: pide {} bytes, usa {} de {}, pico {}", data.size(), m_used,
             m_staging.m_size, m_peak);
    std::memcpy(m_staging.m_mapped + m_used, data.data(), data.size());
    m_pending.push_back({.m_target = target.m_handle,
                         .m_region = {.srcOffset = m_staging.m_offset + m_used,
                                      .dstOffset = target.m_offset + offset,
                                      .size = data.size()}});
    m_used += data.size();
    m_peak = std::max(m_peak, m_used);
}

void uploader::record(VkCommandBuffer commands) {
    MZ_ZONE();
    if (m_pending.empty()) {
        return;
    }
    for (const pending_copy &each : m_pending) {
        m_copy_buffer(commands, m_staging.m_handle, each.m_target, 1, &each.m_region);
    }
    m_pending.clear();

    // Una sola barrera para todas: la escritura de las copias termina antes de que se lean
    // vértices o índices. De memoria y no de buffer, porque ninguno cambia de cola.
    VkMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
    VkDependencyInfo dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    m_pipeline_barrier(commands, &dependency);
}

void uploader::recycle(const buffer_range &staging) {
    MZ_ASSERT(m_pending.empty(), "recycle() con {} subidas sin grabar: se perderían",
              m_pending.size());
    m_staging = staging;
    m_used = 0;
}

} // namespace mz::gpu
