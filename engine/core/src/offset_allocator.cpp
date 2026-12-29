#include "mz/core/offset_allocator.h"

#include "mz/core/assert.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <optional>
#include <utility>

namespace mz::core {

namespace {

// Con más, los 2N + 1 bloques no caben en 32 bits.
constexpr std::uint32_t max_allocation_limit = std::numeric_limits<std::uint32_t>::max() / 2U;

// Redondea hacia arriba al múltiplo de `alignment`, una potencia de 2. En 64 bits, para que
// un tamaño cerca de 2^32 no dé la vuelta.
constexpr std::uint64_t align_up(std::uint64_t value, std::uint64_t alignment) {
    return (value + alignment - 1U) & ~(alignment - 1U);
}

// Los bloques que hacen falta para `max_allocations`. Se revisa aquí porque el pool se crea
// antes de que corra el cuerpo del constructor.
std::uint32_t block_limit(std::uint32_t max_allocations, std::string_view name) {
    MZ_CHECK(max_allocations > 0 && max_allocations <= max_allocation_limit,
             "offset_allocator \"{}\": tope de {} asignaciones (tiene que ser de 1 a {})", name,
             max_allocations, max_allocation_limit);
    return (2U * max_allocations) + 1U;
}

} // namespace

offset_allocator::offset_allocator(arena &memory, std::uint32_t capacity,
                                   std::uint32_t max_allocations, std::string_view name)
    : m_blocks(memory, block_limit(max_allocations, name), name), m_capacity(capacity),
      m_max_allocations(max_allocations), m_name(name) {
    MZ_CHECK(capacity > 0 && capacity % granularity == 0,
             "offset_allocator \"{}\": capacidad {} (tiene que ser un múltiplo de {})", name,
             capacity, granularity);
    add_free_block({}, {}, 0, capacity);
}

// Las cabezas de lista se copian sin limpiar las del origen: con su índice vacío, ninguna se
// vuelve a leer.
offset_allocator::offset_allocator(offset_allocator &&other) noexcept
    : m_blocks(std::move(other.m_blocks)), m_index(std::exchange(other.m_index, {})),
      m_free_heads(other.m_free_heads), m_capacity(std::exchange(other.m_capacity, 0)),
      m_max_allocations(std::exchange(other.m_max_allocations, 0)),
      m_allocation_count(std::exchange(other.m_allocation_count, 0)),
      m_used(std::exchange(other.m_used, 0)), m_peak(other.m_peak),
      m_failures(std::exchange(other.m_failures, 0)), m_name(other.m_name) {}

result<allocation, offset_error> offset_allocator::allocate(std::uint32_t size,
                                                            std::uint32_t alignment) {
    MZ_CHECK(size > 0, "offset_allocator \"{}\": pedido de 0 bytes", m_name);
    MZ_ASSERT(std::has_single_bit(alignment),
              "offset_allocator \"{}\": alineación {} (tiene que ser potencia de 2)", m_name,
              alignment);

    if (m_allocation_count == m_max_allocations) {
        ++m_failures;
        return unexpected{offset_error::too_many_allocations};
    }

    // Todo bloque empieza en un múltiplo de granularity, así que hasta el próximo múltiplo de
    // alignment faltan, como mucho, alignment - granularity bytes. Un bloque con ese lugar de
    // más sirve empiece donde empiece.
    const std::uint64_t rounded = align_up(size, granularity);
    const std::uint64_t worst_padding = std::max(alignment, granularity) - granularity;
    const std::uint64_t needed = rounded + worst_padding;
    std::optional<std::uint32_t> size_class;
    if (needed <= m_capacity) {
        const auto searched = static_cast<std::uint32_t>(needed);
        size_class = m_index.find_at_least(tlsf_index::class_of_request(searched));
    }
    if (!size_class.has_value()) {
        ++m_failures;
        return unexpected{offset_error::no_space};
    }

    const handle<offset_block> taken = m_free_heads[*size_class];
    remove_from_free_list(taken);

    // El bloque se parte en tres: [relleno libre][lo pedido][resto libre]. Los de los costados
    // no se unen con nadie: el vecino de un bloque libre siempre está ocupado.
    offset_block &block = *m_blocks.get(taken);
    const std::uint32_t begin = block.m_offset;
    const std::uint32_t end = begin + block.m_size;
    const auto offset = static_cast<std::uint32_t>(align_up(begin, alignment));
    const auto taken_size = static_cast<std::uint32_t>(rounded);
    const std::uint32_t taken_end = offset + taken_size;

    block.m_offset = offset;
    block.m_size = taken_size;
    block.m_is_free = false;
    if (begin < offset) {
        add_free_block(block.m_previous, taken, begin, offset - begin);
    }
    if (taken_end < end) {
        add_free_block(taken, block.m_next, taken_end, end - taken_end);
    }

    ++m_allocation_count;
    m_used += taken_size;
    m_peak = std::max(m_peak, m_used);
    return allocation{.m_offset = offset, .m_size = taken_size, .m_block = taken};
}

void offset_allocator::free(const allocation &freed) {
    const offset_block *found = m_blocks.get(freed.m_block);
    MZ_CHECK(found != nullptr && !found->m_is_free,
             "offset_allocator \"{}\": free de algo que no está asignado (offset {}, {} bytes)",
             m_name, freed.m_offset, freed.m_size);

    --m_allocation_count;
    m_used -= found->m_size;

    // El rango libre que va a quedar: el bloque, más el vecino de cada lado si está libre. Los
    // bloques unidos desaparecen, y en su lugar nace uno solo. Que el bloque devuelto se
    // destruya siempre es lo que deja viejo a su handle.
    std::uint32_t begin = found->m_offset;
    std::uint32_t end = begin + found->m_size;
    handle<offset_block> previous = found->m_previous;
    handle<offset_block> next = found->m_next;
    m_blocks.destroy(freed.m_block);

    if (const offset_block *before = m_blocks.get(previous);
        before != nullptr && before->m_is_free) {
        begin = before->m_offset;
        const handle<offset_block> merged = std::exchange(previous, before->m_previous);
        remove_from_free_list(merged);
        m_blocks.destroy(merged);
    }
    if (const offset_block *after = m_blocks.get(next); after != nullptr && after->m_is_free) {
        end = after->m_offset + after->m_size;
        const handle<offset_block> merged = std::exchange(next, after->m_next);
        remove_from_free_list(merged);
        m_blocks.destroy(merged);
    }
    add_free_block(previous, next, begin, end - begin);
}

free_space offset_allocator::measure_free_space() const {
    free_space total;
    // Con el índice se saltan las clases vacías, que son casi todas.
    for (auto size_class = m_index.find_at_least(0); size_class.has_value();
         size_class = m_index.find_at_least(*size_class + 1U)) {
        for (const offset_block *block = m_blocks.get(m_free_heads[*size_class]); block != nullptr;
             block = m_blocks.get(block->m_next_free)) {
            total.m_bytes += block->m_size;
            ++total.m_block_count;
            total.m_largest = std::max(total.m_largest, block->m_size);
        }
    }
    return total;
}

void offset_allocator::add_free_block(handle<offset_block> previous, handle<offset_block> next,
                                      std::uint32_t offset, std::uint32_t size) {
    const std::uint32_t size_class = tlsf_index::class_of_block(size);
    handle<offset_block> &head = m_free_heads[size_class];
    // value(): el pool nunca está lleno aquí, porque tiene lugar para el peor caso (2N + 1).
    const handle<offset_block> added = m_blocks
                                           .create(offset_block{.m_offset = offset,
                                                                .m_size = size,
                                                                .m_is_free = true,
                                                                .m_previous = previous,
                                                                .m_next = next,
                                                                .m_previous_free = {},
                                                                .m_next_free = head})
                                           .value();
    if (offset_block *before = m_blocks.get(previous); before != nullptr) {
        before->m_next = added;
    }
    if (offset_block *after = m_blocks.get(next); after != nullptr) {
        after->m_previous = added;
    }
    if (offset_block *old_head = m_blocks.get(head); old_head != nullptr) {
        old_head->m_previous_free = added;
    }
    head = added;
    m_index.mark(size_class);
}

void offset_allocator::remove_from_free_list(handle<offset_block> removed) {
    const offset_block &block = *m_blocks.get(removed);
    offset_block *before = m_blocks.get(block.m_previous_free);
    offset_block *after = m_blocks.get(block.m_next_free);
    if (after != nullptr) {
        after->m_previous_free = block.m_previous_free;
    }
    if (before != nullptr) {
        before->m_next_free = block.m_next_free;
        return;
    }
    // Era el primero de su lista: ahora lo es el que seguía, y si no hay, la clase queda vacía.
    const std::uint32_t size_class = tlsf_index::class_of_block(block.m_size);
    m_free_heads[size_class] = block.m_next_free;
    if (after == nullptr) {
        m_index.clear(size_class);
    }
}

} // namespace mz::core
