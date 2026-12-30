#include "mz/renderer/static_mesh.h"

#include "mz/core/mesh_view.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/uploader.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>

namespace mz::renderer {

static_mesh upload_mesh(gpu::allocator &memory, gpu::uploader &uploads,
                        const core::mesh_view &mesh) {
    const static_mesh made{.m_vertices = memory.create_buffer(mesh.m_vertices.size_bytes(),
                                                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT),
                           .m_indices = memory.create_buffer(mesh.m_indices.size_bytes(),
                                                             VK_BUFFER_USAGE_INDEX_BUFFER_BIT),
                           .m_index_count = static_cast<std::uint32_t>(mesh.m_indices.size())};
    uploads.upload(made.m_vertices.m_range, 0, std::as_bytes(mesh.m_vertices));
    uploads.upload(made.m_indices.m_range, 0, std::as_bytes(mesh.m_indices));
    return made;
}

void destroy_mesh(gpu::allocator &memory, const static_mesh &old) {
    memory.destroy(old.m_indices);
    memory.destroy(old.m_vertices);
}

} // namespace mz::renderer
