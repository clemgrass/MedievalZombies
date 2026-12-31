#pragma once

// piece_mesh: un pedazo de una malla cortada, en la memoria de la GPU. Lo dibuja mesh_pass.
//
// Un pedazo se dibuja con dos llamadas, para no copiar los vértices del modelo:
//
//   1. los triángulos que el corte no tocó    índices del pedazo → vértices del modelo
//   2. el borde del corte y la tapa           índices del pedazo → vértices propios
//
// Todo lo suyo ocupa un solo tramo del bloque de los pedazos:
//
//   [ vértices propios │ índices sobre el modelo │ índices propios ]
//
//   uploads.recycle(ring.allocate(upload_size(data)));
//   const piece_mesh piece = upload_piece(memory, uploads, data);
//   uploads.record(commands);     // antes de dibujarlo por primera vez
//   ...
//   memory.free_piece(piece.m_memory);   // la GPU ya no lo usa (mz/gpu/release_queue.h)

#include "mz/core/mesh_format.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/uploader.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>

namespace mz::renderer {

// Los datos de un pedazo en la CPU. Una de las dos partes puede faltar, pero no las dos.
struct piece_data {
    std::span<const core::mesh_vertex> m_vertices;
    // Tres por triángulo, sobre los vértices del modelo.
    std::span<const std::uint16_t> m_model_indices;
    // Tres por triángulo, sobre m_vertices.
    std::span<const std::uint16_t> m_indices;
};

struct piece_mesh {
    // Empieza con los vértices propios.
    gpu::piece m_memory;
    // Dónde empiezan los índices, desde el comienzo del tramo.
    VkDeviceSize m_model_indices_offset = 0;
    VkDeviceSize m_indices_offset = 0;
    std::uint32_t m_model_index_count = 0;
    std::uint32_t m_index_count = 0;
};

// Cuántas subidas hace upload_piece(), como mucho: una por lista.
inline constexpr std::uint32_t uploads_per_piece = 3;

// Los bytes que ocupa el pedazo en la GPU, y en el staging.
[[nodiscard]] VkDeviceSize upload_size(const piece_data &data);

// Pide el tramo y escribe los datos. `data` ya no hace falta al volver.
[[nodiscard]] piece_mesh upload_piece(gpu::allocator &memory, gpu::uploader &uploads,
                                      const piece_data &data);

} // namespace mz::renderer
