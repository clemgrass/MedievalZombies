#pragma once

// block_space: qué parte de un bloque de la GPU ocupa cada recurso. Es la cuenta, sin Vulkan: el
// VkDeviceMemory y los recursos son de allocator.
//
// Reparte con el offset_allocator del engine, y le suma una regla de Vulkan, la
// bufferImageGranularity. Los buffers guardan sus bytes en orden (lineales) y las imágenes, en el
// orden que prefiere la GPU. Algunas GPUs manejan esa diferencia por página de memoria: si un
// buffer y una imagen comparten una, se pueden corromper entre sí. La granularidad es el tamaño de
// esa página: 1 en la UHD 620 (no hay restricción), 64 en lavapipe.
//
//   sin la regla:   [ buffer ][ imagen          ][ buffer ]
//   páginas:        |          |          |          |
//   con la regla:   [ buffer ]·[ imagen         ·····][ buffer ]
//
// La imagen empieza en una página y ocupa páginas enteras. Los buffers no pagan nada: ninguno
// puede caer en una página de una imagen.

#include "mz/core/arena.h"
#include "mz/core/offset_allocator.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <optional>
#include <string_view>

namespace mz::gpu {

// Cómo guarda sus bytes: el buffer es lineal, y la imagen, de tiling óptimo.
enum class resource_kind : std::uint8_t { buffer, image };

struct block_size {
    // Aparece en los mensajes, y tiene que vivir más que el bloque (un literal).
    std::string_view m_name;
    // Un múltiplo de 16.
    std::uint32_t m_size = 0;
    // Cuántos recursos puede tener a la vez.
    std::uint32_t m_max_resources = 0;
};

class block_space {
public:
    // Pide a `memory` los datos del reparto. `granularity` es la bufferImageGranularity de la
    // GPU: siempre una potencia de 2.
    block_space(core::arena &memory, const block_size &size, VkDeviceSize granularity)
        : m_offsets(memory, size.m_size, size.m_max_resources, size.m_name),
          m_max_resources(size.m_max_resources), m_granularity(granularity) {}

    // El lugar de un recurso, con el tamaño y la alineación que pide el driver. Si no cabe,
    // aborta con el nombre del bloque y su pico, en todos los builds: su tamaño es un contrato.
    [[nodiscard]] core::allocation place(const VkMemoryRequirements &needs, resource_kind kind);

    // Devolver dos veces lo mismo aborta.
    void free(const core::allocation &freed) { m_offsets.free(freed); }

    [[nodiscard]] std::string_view name() const { return m_offsets.name(); }
    [[nodiscard]] std::uint32_t capacity() const { return m_offsets.capacity(); }
    [[nodiscard]] std::uint32_t used() const { return m_offsets.used(); }
    [[nodiscard]] std::uint32_t peak() const { return m_offsets.peak(); }
    [[nodiscard]] std::uint32_t resource_count() const { return m_offsets.allocation_count(); }

private:
    // Como place(), pero vacío si no cabe.
    std::optional<core::allocation> find_place(const VkMemoryRequirements &needs,
                                               resource_kind kind);

    core::offset_allocator m_offsets;
    std::uint32_t m_max_resources;
    VkDeviceSize m_granularity;
};

} // namespace mz::gpu
