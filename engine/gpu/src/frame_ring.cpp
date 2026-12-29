#include "mz/gpu/frame_ring.h"

#include "mz/core/assert.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/frame_loop.h"

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <bit>
#include <cstdint>

namespace mz::gpu {

frame_ring::frame_ring(const buffer_range &memory, VkDeviceSize alignment)
    : m_memory(memory), m_alignment(alignment), m_slot_size(memory.m_size / frames_in_flight) {
    MZ_ASSERT(std::has_single_bit(alignment),
              "anillo por frame: alineación {} (tiene que ser potencia de 2)", alignment);
    MZ_ASSERT(memory.m_offset % alignment == 0 && m_slot_size % alignment == 0,
              "anillo por frame: cada slot mide {} desde {}, y tiene que ser múltiplo de {}",
              m_slot_size, memory.m_offset, alignment);
}

void frame_ring::begin_frame(std::uint32_t slot) {
    MZ_ASSERT(!m_is_open, "anillo por frame: el frame anterior quedó sin cerrar con end_frame()");
    MZ_CHECK(slot < frames_in_flight, "anillo por frame: el slot {} no existe, hay {}", slot,
             frames_in_flight);
    m_slot_start = m_memory.m_offset + (slot * m_slot_size);
    m_used = 0;
    m_is_open = true;
}

void frame_ring::end_frame() {
    MZ_ASSERT(m_is_open, "anillo por frame: end_frame() sin begin_frame()");
    m_is_open = false;
}

buffer_range frame_ring::allocate(VkDeviceSize size, VkDeviceSize alignment) {
    MZ_ASSERT(m_is_open, "anillo por frame: pedido fuera del frame, con la GPU leyendo el slot");
    MZ_ASSERT(size != 0, "anillo por frame: pedido de 0 bytes");
    MZ_ASSERT(std::has_single_bit(alignment),
              "anillo por frame: alineación {} (tiene que ser potencia de 2)", alignment);

    // Se alinea la posición en el VkBuffer, que es la que mira Vulkan, y no la del slot. Con una
    // potencia de 2, ~(a - 1) apaga los bits de abajo.
    const VkDeviceSize needed = std::max(alignment, m_alignment);
    const VkDeviceSize start = (m_slot_start + m_used + needed - 1) & ~(needed - 1);
    const VkDeviceSize end = m_slot_start + m_slot_size;
    // Sin sumar start + size, que con un size enorme da la vuelta y parece caber.
    MZ_CHECK(start <= end && size <= end - start,
             "anillo por frame de la GPU lleno: pide {} bytes (alineación {}), usa {} de {}, "
             "pico {}",
             size, needed, m_used, m_slot_size, m_peak);
    m_used = start + size - m_slot_start;
    m_peak = std::max(m_peak, m_used);
    return {.m_handle = m_memory.m_handle,
            .m_offset = start,
            .m_size = size,
            .m_mapped = m_memory.m_mapped + (start - m_memory.m_offset)};
}

} // namespace mz::gpu
