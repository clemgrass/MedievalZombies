#pragma once

// offset_allocator: reparte un rango de bytes en bloques de cualquier tamaño, que se devuelven
// en cualquier orden. Pedir y devolver son O(1).
//
//   offset_allocator pieces{permanent, 32 * mib, 512, "pedazos"};
//   const auto taken = pieces.allocate(70'000, 32);
//   if (taken.has_value()) {
//       copy_vertices(block_start + taken.value().m_offset);
//       ...
//       pieces.free(taken.value());
//   }
//
// Solo reparte números: recibe el tamaño del rango, no un puntero, y sus datos viven aparte,
// en la arena que se le pasa. Un allocator común (malloc) guarda el tamaño de cada bloque
// justo antes del bloque; este no toca lo que administra. Por eso sirve igual para un bloque
// de la CPU que para un buffer de la GPU, que la CPU quizás ni puede leer.
//
// Sin lugar, allocate() no aborta: devuelve un error, y quien lo usa decide si degrada o
// aborta.
//
// Cómo funciona (TLSF; el índice está explicado en tlsf_index.h):
//
// - El rango está siempre partido en bloques, libres u ocupados, sin huecos entre ellos. Cada
//   bloque conoce a sus dos vecinos.
// - Los bloques libres están, además, en la lista de su clase de tamaño. Pedir toma el primero
//   de la primera clase que alcanza, y lo que sobra vuelve como bloque libre.
// - Devolver une el bloque con sus vecinos libres. Así nunca hay dos bloques libres seguidos,
//   y eso acota cuántos bloques puede haber: con N asignaciones, un hueco antes de cada una y
//   otro al final, 2N + 1. El pool de bloques se crea con ese tamaño y nunca se llena.
//
// Puede decir que no hay lugar aunque exista un bloque que alcanzaba justo, en dos casos:
//
// - el bloque está en la misma clase que el pedido (se pierde menos de 1/32);
// - el pedido tiene una alineación mayor que granularity: busca lugar para el peor relleno,
//   aunque el bloque ya esté alineado.
//
// Encontrarlo pediría recorrer una lista, y pedir dejaría de ser O(1).

#include "mz/core/arena.h"
#include "mz/core/handle.h"
#include "mz/core/pool.h"
#include "mz/core/result.h"
#include "mz/core/tlsf_index.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace mz::core {

// Por qué allocate() no pudo.
enum class offset_error : std::uint8_t {
    // Ningún bloque libre alcanza para el tamaño con su alineación.
    no_space,
    // Ya hay tantas asignaciones vivas como el tope que se dio al crear el allocator.
    too_many_allocations,
};

// Un tramo del rango, libre u ocupado. Es interno del allocator: está aquí porque su pool
// necesita conocer el tipo.
struct offset_block {
    std::uint32_t m_offset = 0;
    std::uint32_t m_size = 0;
    bool m_is_free = false;
    // Los vecinos en el rango; nulo en los extremos.
    handle<offset_block> m_previous;
    handle<offset_block> m_next;
    // Los vecinos en la lista libre de su clase; solo valen si el bloque está libre.
    handle<offset_block> m_previous_free;
    handle<offset_block> m_next_free;
};

// Lo que devuelve allocate(), y lo que pide free().
struct allocation {
    std::uint32_t m_offset = 0;
    // Lo reservado: el tamaño pedido, redondeado a granularity.
    std::uint32_t m_size = 0;
    handle<offset_block> m_block;
};

// Lo que hay libre y en cuántos bloques: cuanto más chico es m_largest al lado de m_bytes, más
// fragmentado está el rango.
struct free_space {
    std::uint32_t m_bytes = 0;
    std::uint32_t m_block_count = 0;
    std::uint32_t m_largest = 0;
};

class offset_allocator {
public:
    // Los tamaños se redondean a múltiplos de 16, y todo offset lo es: evita restos de pocos
    // bytes, que no sirven para nada y ocupan un bloque.
    static constexpr std::uint32_t granularity = 16;

    // Reparte [0, capacity), un múltiplo de granularity: como mucho, 4 GiB menos 16 bytes. Pide
    // a `memory` los datos de los bloques, para `max_allocations` asignaciones vivas a la vez;
    // si no caben, la arena aborta. El nombre aparece en los mensajes y tiene que vivir más
    // que el allocator (un literal).
    offset_allocator(arena &memory, std::uint32_t capacity, std::uint32_t max_allocations,
                     std::string_view name);

    // No se copia: dos allocators entregarían los mismos offsets. Mover se lleva los bloques, y
    // lo asignado sigue valiendo en el nuevo; el origen queda sin capacidad, y pedirle devuelve
    // un error. Sin asignación: se crea una vez y no cambia de rango.
    offset_allocator(const offset_allocator &) = delete;
    offset_allocator &operator=(const offset_allocator &) = delete;
    offset_allocator(offset_allocator &&other) noexcept;
    offset_allocator &operator=(offset_allocator &&) = delete;
    ~offset_allocator() = default;

    // `size` bytes que empiezan en un múltiplo de `alignment` (una potencia de 2). La
    // alineación es la del offset: la del comienzo del rango es de quien lo reservó.
    [[nodiscard]] result<allocation, offset_error> allocate(std::uint32_t size,
                                                            std::uint32_t alignment);

    // Devuelve lo que entregó allocate(). Devolverlo dos veces aborta en todos los builds,
    // aunque ese lugar ya sea de otro. Como en el pool, algo de otro allocator pasa si
    // coinciden su índice y su generación.
    void free(const allocation &freed);

    // Recorre los bloques libres: es para mostrar y para medir, no para antes de cada pedido.
    [[nodiscard]] free_space measure_free_space() const;

    [[nodiscard]] std::uint32_t capacity() const { return m_capacity; }
    // Los bytes asignados. El relleno de alineación no cuenta: sigue libre.
    [[nodiscard]] std::uint32_t used() const { return m_used; }
    // Lo más que estuvo asignado a la vez, desde que se creó.
    [[nodiscard]] std::uint32_t peak() const { return m_peak; }
    [[nodiscard]] std::uint32_t allocation_count() const { return m_allocation_count; }
    // Cuántos pedidos rechazó, por cualquiera de los dos errores.
    [[nodiscard]] std::uint32_t failures() const { return m_failures; }
    [[nodiscard]] std::string_view name() const { return m_name; }

private:
    // Crea un bloque libre entre dos vecinos y lo pone primero en la lista de su clase.
    void add_free_block(handle<offset_block> previous, handle<offset_block> next,
                        std::uint32_t offset, std::uint32_t size);
    // Lo saca de la lista de su clase. Sigue existiendo, con sus vecinos.
    void remove_from_free_list(handle<offset_block> removed);

    pool<offset_block> m_blocks;
    tlsf_index m_index;
    // El primer bloque libre de cada clase; nulo si no tiene.
    std::array<handle<offset_block>, tlsf_index::class_count> m_free_heads{};
    std::uint32_t m_capacity;
    std::uint32_t m_max_allocations;
    std::uint32_t m_allocation_count = 0;
    std::uint32_t m_used = 0;
    std::uint32_t m_peak = 0;
    std::uint32_t m_failures = 0;
    std::string_view m_name;
};

} // namespace mz::core
