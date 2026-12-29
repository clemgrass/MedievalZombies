#pragma once

// memory_plan: en qué memoria viven los bloques de la GPU, y cómo llegan los datos ahí. Se
// decide una vez, al iniciar, con lo que reporta Vulkan.
//
// Una GPU tiene heaps (memorias físicas, con su tamaño) y tipos de memoria: cada tipo es un
// heap más lo que se puede hacer con él. Dos banderas importan aquí:
//
//   DEVICE_LOCAL   es la memoria rápida para la GPU
//   HOST_VISIBLE   la CPU la puede mapear y escribir con un puntero
//
// En una GPU integrada, las dos son la misma RAM. En una dedicada, la memoria local es la VRAM,
// al otro lado del bus PCIe, y la CPU la ve entera (ReBAR), por una ventana de 256 MiB, o nada.
// De ahí salen las dos rutas:
//
//   direct    los bloques son locales y visibles: la CPU escribe en ellos y no hay copia
//   staging   los bloques son solo locales: la CPU escribe en un buffer aparte, y la GPU copia
//
// La ruta es direct si el heap local más grande tiene un tipo visible que los recursos admiten.
// Que exista un tipo local y visible no basta: en una dedicada sin ReBAR es la ventana de
// 256 MiB, no la VRAM.

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <optional>

namespace mz::gpu {

enum class upload_route : std::uint8_t { direct, staging };

// force_staging es para los tests: así la ruta de una GPU dedicada corre también en lavapipe y
// en una integrada.
enum class route_request : std::uint8_t { automatic, force_staging };

// Los tipos de memoria que admiten los recursos, un bit por tipo (los memoryTypeBits de
// Vulkan). Las banderas de un tipo no dicen qué se puede guardar en él: la UHD 620 repite sus
// tres tipos, y los repetidos no admiten imágenes.
struct memory_needs {
    // Los que admiten todo lo que va a vivir en los bloques: buffers, color y profundidad.
    std::uint32_t m_block_types = 0;
    // Los que admiten los buffers que la CPU escribe por las dos rutas: el de lo que vive un
    // frame, y el de staging.
    std::uint32_t m_upload_types = 0;
};

struct memory_plan {
    upload_route m_route = upload_route::direct;
    // La posición del tipo en VkPhysicalDeviceMemoryProperties::memoryTypes.
    std::uint32_t m_block_type = 0;
    // El de los buffers que la CPU escribe siempre. En la ruta directa es el mismo; en la de
    // staging es RAM, y la GPU la lee a través del bus: alcanza para lo que cambia cada frame,
    // que es poco y se lee una vez.
    std::uint32_t m_upload_type = 0;
};

// Vacío si ningún tipo sirve: la GPU no puede correr el juego.
[[nodiscard]] std::optional<memory_plan> plan_memory(const VkPhysicalDeviceMemoryProperties &memory,
                                                     const memory_needs &needs,
                                                     route_request request);

} // namespace mz::gpu
