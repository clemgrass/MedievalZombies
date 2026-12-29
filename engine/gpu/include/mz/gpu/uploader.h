#pragma once

// uploader: escribe datos en los buffers de allocator, por la ruta que tenga la GPU. Quien lo
// usa no pregunta cuál es.
//
//   uploads.upload(mesh.m_range, 0, vertices);   // directo, o a staging y anota la copia
//   uploads.record(commands);                    // graba las copias y su barrera
//   ...enviar commands, y esperar a que la GPU termine...
//   uploads.recycle();                           // el staging queda libre
//
//   direct    CPU ──memcpy──> bloque
//   staging   CPU ──memcpy──> staging ──vkCmdCopyBuffer──> bloque
//
// La ruta la dice cada tramo: si está mapeado, la CPU escribe en él. record() y recycle() se
// llaman siempre; en la ruta directa no hacen nada.
//
// Solo buffers. Una imagen de tiling óptimo guarda sus bytes en un orden que solo conoce la GPU,
// así que necesita una copia en las dos rutas.
//
// El staging lleno aborta con su pico, en todos los builds.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"

#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace mz::gpu {

class uploader {
public:
    // `staging` es de donde salen las copias: el de allocator, o vacío en la ruta directa.
    // `max_copies`, cuántas subidas caben entre dos record(). Pide su lista a `memory`.
    uploader(const device &gpu, core::arena &memory, const buffer_range &staging,
             std::uint32_t max_copies);

    // Escribe `data` en `target`, desde `offset`. Dos subidas del mismo record() no pueden
    // pisarse: sus copias no tienen un orden entre sí. La GPU no puede estar usando el tramo.
    // Pasarse del final del tramo aborta: escribiría en el recurso de otro.
    void upload(const buffer_range &target, VkDeviceSize offset, std::span<const std::byte> data);

    // Graba las copias anotadas, y una barrera para que lo que se dibuje después, en estos
    // comandos o en los siguientes, lea los datos nuevos. Va fuera de vkCmdBeginRendering.
    void record(VkCommandBuffer commands);

    // La GPU ya terminó con todo lo que grabó record().
    void recycle();

    // Lo ocupado del staging, y lo más que se ocupó.
    [[nodiscard]] VkDeviceSize used() const { return m_used; }
    [[nodiscard]] VkDeviceSize peak() const { return m_peak; }

private:
    struct pending_copy {
        VkBuffer m_target = VK_NULL_HANDLE;
        VkBufferCopy m_region{};
    };

    PFN_vkCmdCopyBuffer m_copy_buffer;
    PFN_vkCmdPipelineBarrier2 m_pipeline_barrier;
    buffer_range m_staging;
    core::fixed_vector<pending_copy> m_pending;
    VkDeviceSize m_used = 0;
    VkDeviceSize m_peak = 0;
};

} // namespace mz::gpu
