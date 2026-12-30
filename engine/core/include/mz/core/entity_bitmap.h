#pragma once

// entity_bitmap: un conjunto de entidades, con un bit por índice. Dice quién tiene un
// componente (component_table.h) y quién está marcada para destruirse (entity.h).
//
// Dos cosas salen gratis de esta forma:
//
// - Recorrerlo de menor a mayor da el orden de id, sin ordenar nada y sin importar en qué
//   orden se prendieron los bits.
// - Cruzar dos conjuntos es un AND por cada 64 entidades (query.h).

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstdint>
#include <string_view>

namespace mz::core {

class entity_bitmap {
public:
    static constexpr std::uint32_t word_bits = 64;

    // Pide a `memory` lugar para `capacity` entidades, todas fuera del conjunto.
    entity_bitmap(arena &memory, std::uint32_t capacity, std::string_view name)
        : m_words(memory, (capacity + word_bits - 1) / word_bits, name) {
        while (!m_words.full()) {
            m_words.push_back(0);
        }
    }

    void set(std::uint32_t index) { m_words[index / word_bits] |= bit_of(index); }
    void clear(std::uint32_t index) { m_words[index / word_bits] &= ~bit_of(index); }
    [[nodiscard]] bool test(std::uint32_t index) const {
        return (m_words[index / word_bits] & bit_of(index)) != 0;
    }

    // Si hay alguna.
    [[nodiscard]] bool any() const {
        return std::ranges::any_of(m_words.span(), [](std::uint64_t word) { return word != 0; });
    }

    // Los bits de las entidades [64 * i, 64 * i + 64).
    [[nodiscard]] std::uint64_t word(std::uint32_t i) const { return m_words[i]; }
    [[nodiscard]] std::uint32_t word_count() const {
        return static_cast<std::uint32_t>(m_words.size());
    }

    // El índice de la primera entidad de `bits`, la palabra `i`. `bits` no puede ser 0.
    [[nodiscard]] static std::uint32_t first_index(std::uint32_t i, std::uint64_t bits) {
        return (i * word_bits) + static_cast<std::uint32_t>(std::countr_zero(bits));
    }

private:
    static constexpr std::uint64_t bit_of(std::uint32_t index) {
        return std::uint64_t{1} << (index % word_bits);
    }

    fixed_vector<std::uint64_t> m_words;
};

// Llama a function(índice) por cada entidad que está en todos los conjuntos `required` y no en
// `skipped`, en orden de id. Es el recorrido de una tabla y el de una consulta.
//
// `skipped` se vuelve a leer antes de cada entidad, porque la función puede agregarle otras: la
// que se marca durante el recorrido ya no se visita. Leerlo una vez por palabra haría depender
// eso de si las dos entidades comparten palabra.
template <std::invocable<std::uint32_t> Function, std::same_as<entity_bitmap>... Bitmaps>
void for_each_in_all(const entity_bitmap &skipped, Function function, const Bitmaps &...required) {
    for (std::uint32_t i = 0; i < skipped.word_count(); ++i) {
        std::uint64_t pending = (required.word(i) & ...);
        while ((pending &= ~skipped.word(i)) != 0) {
            const std::uint32_t index = entity_bitmap::first_index(i, pending);
            pending &= pending - 1; // apaga el bit prendido más bajo
            function(index);
        }
    }
}

} // namespace mz::core
