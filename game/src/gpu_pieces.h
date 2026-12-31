#pragma once

// Los pedazos en la GPU. La simulación los crea y los destruye en el almacén de la CPU, sin saber
// que alguien los dibuja; una vez por frame, sync() pone la GPU al día:
//
//   gpu_pieces on_gpu{memory, store.capacity()};
//   ...
//   std::optional<frame> current = frames.begin(output);
//   ring.begin_frame(current->m_slot);
//   on_gpu.sync(store, {...});           // antes de empezar a dibujar
//   ... on_gpu.get(h) ...
//
// El orden dentro de sync():
//
//   1. libera los que la GPU ya terminó de usar
//   2. los que murieron pasan a esperar: la GPU quizás dibuja todavía el frame anterior
//   3. sube los nuevos

#include "mz/core/arena.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/frame_ring.h"
#include "mz/gpu/release_queue.h"
#include "mz/gpu/uploader.h"
#include "mz/renderer/piece_mesh.h"
#include "mz/slicing/piece_cache.h"
#include "mz/slicing/piece_store.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace mz::game {

class gpu_pieces {
public:
    // Las subidas que hace sync(), como mucho, con `max_pieces` en el almacén: las que tiene que
    // aceptar el uploader.
    [[nodiscard]] static constexpr std::uint32_t max_uploads(std::uint32_t max_pieces) {
        return max_pieces * renderer::uploads_per_piece;
    }
    // Los pedazos que puede haber a la vez en el allocator: los vivos y los que esperan.
    [[nodiscard]] static constexpr std::uint32_t max_allocated(std::uint32_t max_pieces) {
        return max_pieces * (1 + gpu::frames_in_flight);
    }

    // `max_pieces` es la capacidad del almacén.
    gpu_pieces(core::arena &memory, std::uint32_t max_pieces);

    struct frame_resources {
        gpu::allocator &m_memory;
        gpu::uploader &m_uploads;
        gpu::frame_ring &m_ring;
        const gpu::frame_loop &m_frames;
        VkCommandBuffer m_commands;
    };
    // Con el anillo abierto, sin subidas pendientes en el uploader, y antes de la pasada de color:
    // dentro de ella no se puede copiar.
    void sync(const slicing::piece_store &store, const frame_resources &frame);

    // Libera todo, después de frame_loop::finish().
    void destroy(gpu::allocator &memory);

    // El pedazo, o nullptr si no está en la GPU. Vale hasta el próximo sync().
    [[nodiscard]] const renderer::piece_mesh *get(slicing::piece_handle h) const {
        return m_living.get(h);
    }

private:
    slicing::piece_cache<renderer::piece_mesh> m_living;
    gpu::release_queue<gpu::piece> m_waiting;
};

} // namespace mz::game
