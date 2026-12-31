#include "mz/slicing/piece_store.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <memory>
#include <string_view>

namespace mz::slicing {

namespace {

constexpr std::string_view store_name = "almacén de pedazos";

// Copia `source` en `target`, avanza `target` hasta el final de lo copiado y devuelve el tramo.
template <typename T> std::span<const T> append(std::byte *&target, std::span<const T> source) {
    // Bytes sin objetos: uninitialized_copy los construye ahí.
    T *const first = reinterpret_cast<T *>(target);
    std::uninitialized_copy(source.begin(), source.end(), first);
    target += source.size_bytes();
    return {first, source.size()};
}

} // namespace

piece_store::piece_store(core::arena &memory, std::uint32_t bytes, std::uint32_t max_pieces)
    : m_pieces(memory, max_pieces, store_name), m_space(memory, bytes, max_pieces, store_name),
      m_bytes(memory.allocate(bytes, core::offset_allocator::granularity)) {}

piece_handle piece_store::create(const mesh_pieces &cut, const piece &one) {
    MZ_ZONE();
    const auto vertices = cut.m_vertices.span().subspan(one.m_first_vertex, one.m_vertex_count);
    const auto model_indices =
        cut.m_model_indices.span().subspan(one.m_first_model_index, one.m_model_index_count);
    const auto indices = cut.m_indices.span().subspan(one.m_first_index, one.m_skin_index_count +
                                                                             one.m_cap_index_count);

    // De mayor a menor alineación: entre las tres partes no hace falta relleno.
    static_assert(alignof(core::mesh_vertex) <= core::offset_allocator::granularity);
    static_assert(alignof(core::mesh_vertex) >= alignof(std::uint16_t));
    const auto size = static_cast<std::uint32_t>(vertices.size_bytes() +
                                                 model_indices.size_bytes() + indices.size_bytes());
    const auto place = m_space.allocate(size, core::offset_allocator::granularity);
    MZ_CHECK(place.has_value(),
             "{} lleno: pide {} bytes, usa {} de {}, pico {}, en {} pedazos de {}", store_name,
             size, m_space.used(), m_space.capacity(), m_space.peak(), m_pieces.size(), capacity());

    std::byte *next = m_bytes + place.value().m_offset;
    piece_geometry stored{.m_vertices = append(next, vertices),
                          .m_model_indices = append(next, model_indices),
                          .m_indices = append(next, indices),
                          .m_place = place.value()};
    return m_pieces.create(stored).value();
}

void piece_store::destroy(piece_handle old) {
    const piece_geometry *const geometry = m_pieces.get(old);
    MZ_CHECK(geometry != nullptr, "{}: destroy de un pedazo que ya no existe (índice {})",
             store_name, old.index());
    m_space.free(geometry->m_place);
    m_pieces.destroy(old);
}

} // namespace mz::slicing
