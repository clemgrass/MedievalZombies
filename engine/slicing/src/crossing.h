#pragma once

// Cómo cruza el plano un triángulo. Con el desempate del 0 hay solo dos respuestas por vértice,
// así que un triángulo cruzado tiene siempre un vértice solo de un lado y los otros dos del
// otro. No hay más casos.
//
//            lone
//            ╱  ╲          el borde se recorre lone → next → previous → lone
//      ─────╱────╲─────    y cruza el plano dos veces: en lone–next y en previous–lone
//         ╱        ╲
//      next ──── previous

#include "mz/core/zone.h"
#include "mz/slicing/classify.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace mz::slicing {

struct crossing {
    // Vértices de la malla, en el sentido de giro del triángulo.
    std::uint32_t m_lone;
    std::uint32_t m_next;
    std::uint32_t m_previous;
    // El lado de m_lone. Los otros dos están del contrario.
    plane_side m_lone_side;
};

// Vacío si los tres vértices están del mismo lado. `corners` son los tres índices de un
// triángulo.
[[nodiscard]] inline std::optional<crossing>
find_crossing(std::span<const std::uint32_t, 3> corners, const signed_distances &distances) {
    MZ_TRACE_ONLY();
    const std::array sides{side_of(distances.m_values[corners[0]]),
                           side_of(distances.m_values[corners[1]]),
                           side_of(distances.m_values[corners[2]])};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::size_t next = (i + 1) % 3;
        const std::size_t previous = (i + 2) % 3;
        if (sides[i] != sides[next] && sides[i] != sides[previous]) {
            return crossing{.m_lone = corners[i],
                            .m_next = corners[next],
                            .m_previous = corners[previous],
                            .m_lone_side = sides[i]};
        }
    }
    return std::nullopt;
}

} // namespace mz::slicing
