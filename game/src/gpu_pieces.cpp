#include "gpu_pieces.h"

#include "mz/core/zone.h"

#include <cstddef>
#include <limits>

namespace mz::game {

namespace {

renderer::piece_data data_of(const slicing::piece_geometry &geometry) {
    return {.m_vertices = geometry.m_vertices,
            .m_model_indices = geometry.m_model_indices,
            .m_indices = geometry.m_indices};
}

} // namespace

// En la cola caben los que mueren en los frames que la GPU tiene en vuelo, aunque en cada uno
// mueran todos.
gpu_pieces::gpu_pieces(core::arena &memory, std::uint32_t max_pieces)
    : m_living(memory, max_pieces),
      m_waiting(memory, std::size_t{max_pieces} * gpu::frames_in_flight,
                "pedazos por liberar de la GPU") {}

void gpu_pieces::sync(const slicing::piece_store &store, const frame_resources &frame) {
    MZ_ZONE();
    m_waiting.collect(frame.m_frames.completed(),
                      [&](const gpu::piece &old) { frame.m_memory.free_piece(old); });
    m_living.drop_dead(store, [&](const renderer::piece_mesh &old) {
        m_waiting.retire(old.m_memory, frame.m_frames.started());
    });

    VkDeviceSize bytes = 0;
    m_living.for_each_missing(store, [&](const slicing::piece_geometry &geometry) {
        bytes += renderer::upload_size(data_of(geometry));
    });
    if (bytes == 0) {
        return;
    }
    frame.m_uploads.recycle(frame.m_ring.allocate(bytes));
    m_living.add_missing(store, [&](const slicing::piece_geometry &geometry) {
        return renderer::upload_piece(frame.m_memory, frame.m_uploads, data_of(geometry));
    });
    frame.m_uploads.record(frame.m_commands);
}

void gpu_pieces::destroy(gpu::allocator &memory) {
    // La GPU ya terminó: ninguno tiene que esperar.
    m_waiting.collect(std::numeric_limits<std::uint64_t>::max(),
                      [&](const gpu::piece &old) { memory.free_piece(old); });
    m_living.clear([&](const renderer::piece_mesh &old) { memory.free_piece(old.m_memory); });
}

} // namespace mz::game
