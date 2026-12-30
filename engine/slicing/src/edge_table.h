#pragma once

// La tabla hash que recuerda qué número le tocó a cada arista cruzada. Es de direccionamiento
// abierto con sondeo lineal: un solo arreglo, y si el lugar de una arista está ocupado por otra,
// se prueba el siguiente.
//
// Solo se consulta, nunca se recorre: el orden de sus lugares depende del hash, y un resultado
// que saliera de ese orden cambiaría al cambiar la función. Los números los pone quien la usa,
// en el orden de los triángulos.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/zone.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace mz::slicing {

class edge_table {
public:
    // Lugar para `max_edges` aristas distintas; quien la usa no agrega más. Se piden al menos el
    // doble de lugares, en una potencia de 2: con la tabla a medio llenar como mucho, un sondeo
    // termina en pocos pasos, y siempre termina, porque quedan lugares vacíos.
    edge_table(core::arena &memory, std::size_t max_edges)
        : m_slots(memory, std::bit_ceil(2 * std::max(max_edges, std::size_t{1})),
                  "tabla de aristas"),
          m_shift(64U - static_cast<unsigned>(std::countr_zero(m_slots.capacity()))) {
        while (!m_slots.full()) {
            m_slots.push_back({.m_key = empty, .m_value = 0});
        }
    }

    // El número de la arista (first, second). Si no estaba, la agrega con el número `fresh` y
    // lo devuelve. La arista (a, b) y la (b, a) son dos distintas: quien llama las ordena. Los
    // dos extremos son distintos siempre: están en lados opuestos del plano.
    [[nodiscard]] std::uint32_t find_or_insert(std::uint32_t first, std::uint32_t second,
                                               std::uint32_t fresh) {
        MZ_TRACE_ONLY();
        const std::uint64_t key = (std::uint64_t{first} << 32U) | second;
        // Hash de Fibonacci (Knuth, The Art of Computer Programming, tomo 3, sección 6.4):
        // multiplicar por 2^64 dividido por la razón áurea reparte las claves seguidas, y los
        // bits de arriba del producto, que dependen de toda la clave, son el lugar.
        std::size_t slot = (key * 0x9E37'79B9'7F4A'7C15U) >> m_shift;
        while (m_slots[slot].m_key != key) {
            if (m_slots[slot].m_key == empty) {
                m_slots[slot] = {.m_key = key, .m_value = fresh};
                return fresh;
            }
            slot = (slot + 1) % m_slots.size();
        }
        return m_slots[slot].m_value;
    }

private:
    // Sería la arista de un vértice consigo mismo, que no existe.
    static constexpr std::uint64_t empty = std::numeric_limits<std::uint64_t>::max();

    struct entry {
        std::uint64_t m_key;
        std::uint32_t m_value;
    };

    core::fixed_vector<entry> m_slots;
    unsigned m_shift;
};

} // namespace mz::slicing
