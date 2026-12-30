#pragma once

// static_mesh: una malla cocinada, en la memoria de la GPU. La dibuja mesh_pass.
//
//   const static_mesh room = upload_mesh(memory, uploads, view);
//   ...
//   uploads.record(commands);     // antes de dibujarla por primera vez
//   ...
//   destroy_mesh(memory, room);   // la GPU ya no la usa
//
// Es un valor simple, como los buffers que guarda (mz/gpu/allocator.h): soltarla es explícito.

#include "mz/core/mesh_view.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/uploader.h"

#include <cstdint>

namespace mz::renderer {

struct static_mesh {
    // core::mesh_vertex.
    gpu::buffer m_vertices;
    // De 32 bits, como salen del cocinador.
    gpu::buffer m_indices;
    std::uint32_t m_index_count = 0;
};

// Pide los dos buffers al bloque permanente y escribe los datos. `mesh` ya no hace falta al
// volver: si la GPU necesita una copia, sus datos quedaron en el staging.
[[nodiscard]] static_mesh upload_mesh(gpu::allocator &memory, gpu::uploader &uploads,
                                      const core::mesh_view &mesh);

// La GPU ya no puede estar usándola.
void destroy_mesh(gpu::allocator &memory, const static_mesh &old);

} // namespace mz::renderer
