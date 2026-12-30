#include "mz/core/mesh_view.h"

#include "mz/core/asset_format.h"
#include "mz/core/mesh_format.h"
#include "mz/core/result.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace mz::core {
namespace {

// Los elementos de una sección, en su lugar. Vacío si no hay ninguno o si el último está cortado.
//
// Aquí no se copia, como en las cabeceras (raw_bytes.h): son los datos enteros, y el formato
// existe para usarlos tal como llegan. La sección empieza en un múltiplo de
// asset_section_alignment, que alcanza para cualquiera de estos tipos.
template <typename T> std::span<const T> elements_of(std::span<const std::byte> bytes) {
    static_assert(alignof(T) <= asset_section_alignment);
    if (bytes.size() % sizeof(T) != 0) {
        return {};
    }
    return {reinterpret_cast<const T *>(bytes.data()), bytes.size() / sizeof(T)};
}

bool all_below(std::span<const std::uint32_t> values, std::size_t limit) {
    return std::ranges::all_of(values, [limit](std::uint32_t value) { return value < limit; });
}

} // namespace

result<mesh_view, mesh_error> read_mesh(const asset_view &asset) {
    if (asset.kind() != asset_kind::mesh) {
        return unexpected{mesh_error::not_a_mesh};
    }
    const std::optional<section_view> vertices = asset.find(section_kind::mesh_vertices);
    const std::optional<section_view> indices = asset.find(section_kind::mesh_indices);
    const std::optional<section_view> submeshes = asset.find(section_kind::mesh_submeshes);
    const std::optional<section_view> weld = asset.find(section_kind::mesh_weld);
    const std::optional<section_view> shells = asset.find(section_kind::mesh_shells);
    if (!vertices || !indices || !submeshes || !weld || !shells) {
        return unexpected{mesh_error::missing_section};
    }

    const mesh_view mesh{.m_vertices = elements_of<mesh_vertex>(vertices->m_bytes),
                         .m_indices = elements_of<std::uint32_t>(indices->m_bytes),
                         .m_submeshes = elements_of<mesh_submesh>(submeshes->m_bytes),
                         .m_weld = elements_of<std::uint32_t>(weld->m_bytes),
                         .m_shells = elements_of<std::uint32_t>(shells->m_bytes)};
    // Con los vértices no vacíos, comparar los largos descarta también las otras dos vacías.
    const std::size_t vertex_count = mesh.m_vertices.size();
    if (mesh.m_vertices.empty() || mesh.m_indices.empty() || mesh.m_submeshes.empty() ||
        mesh.m_indices.size() % 3 != 0 || mesh.m_weld.size() != vertex_count ||
        mesh.m_shells.size() != vertex_count) {
        return unexpected{mesh_error::bad_section_size};
    }

    if (!all_below(mesh.m_indices, vertex_count) || !all_below(mesh.m_weld, vertex_count) ||
        !all_below(mesh.m_shells, vertex_count)) {
        return unexpected{mesh_error::index_out_of_range};
    }
    const std::size_t index_count = mesh.m_indices.size();
    const bool submeshes_fit =
        std::ranges::all_of(mesh.m_submeshes, [index_count](const mesh_submesh &each) {
            // Restar y no sumar: el final podría dar la vuelta en 32 bits y parecer que cabe.
            return each.m_first_index <= index_count &&
                   each.m_index_count <= index_count - each.m_first_index;
        });
    if (!submeshes_fit) {
        return unexpected{mesh_error::submesh_out_of_range};
    }
    return mesh;
}

} // namespace mz::core
