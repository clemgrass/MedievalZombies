#pragma once

// tlsf_index: encuentra en O(1) una clase de tamaño que tenga bloques libres. Es el índice de
// TLSF (Two-Level Segregated Fit; Masmano, Ripoll, Crespo y Real, 2004): solo sabe de clases
// y de bits. Las listas de bloques de cada clase son de offset_allocator.
//
// Los tamaños se agrupan en clases, en dos niveles:
//
// - el primero es la potencia de 2 (de 65 536 a 131 072);
// - el segundo parte esa potencia en 32 tramos iguales (de 2048 cada uno).
//
// Desde 32 en adelante, el ancho de una clase es 1/32 de su potencia de 2: crece con el
// tamaño, y con 896 clases se cubren los 32 bits. Los tamaños de 0 a 31 son el nivel 0, con
// una clase para cada uno.
//
//   tamaño 70 000 = 2^16 + 4464  →  tramo 4464 / 2048 = 2  →  la clase [69 632, 71 680)
//
// Un bloque libre se guarda en la clase que contiene su tamaño (class_of_block). Un pedido
// busca desde la primera clase cuyo comienzo ya alcanza (class_of_request): ahí sirve
// cualquier bloque, así que se toma el primero de la lista, sin recorrerla. El precio: un
// bloque de la misma clase que el pedido, que quizás alcanzaba, no se mira. Se pierde menos
// de 1/32 del pedido.
//
// Un bit por clase dice si tiene bloques, y un bit por nivel, si alguna de sus 32 clases los
// tiene. Buscar es tapar los bits de las clases más chicas y contar los ceros de la derecha,
// una vez por nivel: son dos instrucciones de la CPU, no un recorrido.

#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <optional>

namespace mz::core {

class tlsf_index {
public:
    static constexpr std::uint32_t subdivision_bits = 5;
    static constexpr std::uint32_t subdivisions = std::uint32_t{1} << subdivision_bits;
    // El nivel 0 (de 0 a 31) y uno por cada potencia de 2, de 2^5 a 2^31.
    static constexpr std::uint32_t level_count = 32 - subdivision_bits + 1;
    static constexpr std::uint32_t class_count = level_count * subdivisions;

    // La clase que contiene `size`: donde se guarda un bloque libre de ese tamaño.
    [[nodiscard]] static constexpr std::uint32_t class_of_block(std::uint32_t size) {
        // Los 6 bits más altos de un tamaño dan su clase: el primero es la potencia de 2 y los
        // otros cinco, el tramo. Como `size >> shift` ya va de 32 a 63, el 32 suma el nivel
        // que falta. Hasta 63 no hay nada que correr, y la clase es el tamaño.
        const std::uint32_t shift = width_bits(size);
        return (shift * subdivisions) + (size >> shift);
    }

    // La primera clase donde todos los bloques miden `size` o más. Para los tamaños más
    // grandes que el comienzo de la última clase no hay ninguna, y devuelve class_count.
    [[nodiscard]] static constexpr std::uint32_t class_of_request(std::uint32_t size) {
        // Si el tamaño no cae justo en el comienzo de su clase, la siguiente. Sumar 1 pasa
        // solo del último tramo de una potencia al primero de la que sigue.
        const std::uint32_t below_start = size & ((std::uint32_t{1} << width_bits(size)) - 1U);
        return class_of_block(size) + (below_start != 0 ? 1U : 0U);
    }

    // La clase tiene bloques libres.
    void mark(std::uint32_t size_class) {
        const std::uint32_t level = size_class / subdivisions;
        m_classes[level] |= bit(size_class % subdivisions);
        m_levels |= bit(level);
    }

    // La clase se quedó sin bloques libres.
    void clear(std::uint32_t size_class) {
        const std::uint32_t level = size_class / subdivisions;
        m_classes[level] &= ~bit(size_class % subdivisions);
        if (m_classes[level] == 0) {
            m_levels &= ~bit(level);
        }
    }

    // La clase más chica con bloques, desde `size_class` en adelante. Acepta class_count (lo
    // que da un pedido demasiado grande): ahí no hay nada.
    [[nodiscard]] std::optional<std::uint32_t> find_at_least(std::uint32_t size_class) const {
        if (size_class >= class_count) {
            return std::nullopt;
        }
        // Primero, en el mismo nivel: las clases desde la pedida.
        const std::uint32_t level = size_class / subdivisions;
        const std::uint32_t same_level = m_classes[level] & from_bit(size_class % subdivisions);
        if (same_level != 0) {
            return (level * subdivisions) + lowest_bit(same_level);
        }
        // Si no, el primer nivel más alto que tenga algo, y su clase más chica: cualquiera de
        // ahí alcanza. level + 1 es 28 como mucho, así que correr los bits es válido.
        const std::uint32_t higher_levels = m_levels & from_bit(level + 1U);
        if (higher_levels == 0) {
            return std::nullopt;
        }
        const std::uint32_t found = lowest_bit(higher_levels);
        return (found * subdivisions) + lowest_bit(m_classes[found]);
    }

private:
    // log2 del ancho de la clase de `size`: 0 (ancho 1) hasta 63, 1 hasta 127, 2 hasta 255...
    [[nodiscard]] static constexpr std::uint32_t width_bits(std::uint32_t size) {
        // Con el bit de las subdivisiones encendido, los tamaños chicos también dan 0.
        const auto digits = static_cast<std::uint32_t>(std::bit_width(size | subdivisions));
        return digits - (subdivision_bits + 1U);
    }

    [[nodiscard]] static constexpr std::uint32_t bit(std::uint32_t position) {
        return std::uint32_t{1} << position;
    }
    // Los bits desde `position` hacia arriba.
    [[nodiscard]] static constexpr std::uint32_t from_bit(std::uint32_t position) {
        return std::numeric_limits<std::uint32_t>::max() << position;
    }
    [[nodiscard]] static constexpr std::uint32_t lowest_bit(std::uint32_t bits) {
        return static_cast<std::uint32_t>(std::countr_zero(bits));
    }

    // Un bit por nivel con alguna clase marcada, y los 32 bits de las clases de cada nivel.
    std::uint32_t m_levels = 0;
    std::array<std::uint32_t, level_count> m_classes{};
};

} // namespace mz::core
