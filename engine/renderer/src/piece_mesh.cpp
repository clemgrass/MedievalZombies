#include "mz/renderer/piece_mesh.h"

#include "mz/core/zone.h"

#include <cstddef>

namespace mz::renderer {

VkDeviceSize upload_size(const piece_data &data) {
    return data.m_vertices.size_bytes() + data.m_model_indices.size_bytes() +
           data.m_indices.size_bytes();
}

piece_mesh upload_piece(gpu::allocator &memory, gpu::uploader &uploads, const piece_data &data) {
    MZ_ZONE();
    // De mayor a menor alineación: entre las tres listas no hace falta relleno.
    const piece_mesh made{
        .m_memory = memory.allocate_piece(upload_size(data), sizeof(core::mesh_vertex)),
        .m_model_indices_offset = data.m_vertices.size_bytes(),
        .m_indices_offset = data.m_vertices.size_bytes() + data.m_model_indices.size_bytes(),
        .m_model_index_count = static_cast<std::uint32_t>(data.m_model_indices.size()),
        .m_index_count = static_cast<std::uint32_t>(data.m_indices.size())};
    const auto write = [&](VkDeviceSize offset, std::span<const std::byte> bytes) {
        if (!bytes.empty()) {
            uploads.upload(made.m_memory.m_range, offset, bytes);
        }
    };
    write(0, std::as_bytes(data.m_vertices));
    write(made.m_model_indices_offset, std::as_bytes(data.m_model_indices));
    write(made.m_indices_offset, std::as_bytes(data.m_indices));
    return made;
}

} // namespace mz::renderer
