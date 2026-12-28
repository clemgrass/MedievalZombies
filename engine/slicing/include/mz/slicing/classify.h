#pragma once

// El primer paso del corte: de qué lado del plano está cada vértice.
//
// Todo lo que viene después (qué aristas cruza el plano, qué triángulos se parten) sale de
// estas distancias, y nadie vuelve a medir. Por eso la respuesta no se puede contradecir: dos
// triángulos que comparten un vértice leen el mismo número, aunque el redondeo lo haya dejado
// del lado "equivocado". Si cada triángulo midiera por su cuenta, dos vecinos podrían no estar
// de acuerdo, y entre ellos quedaría una grieta.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/plane.h"
#include "mz/slicing/mesh.h"

#include <cstdint>

namespace mz::slicing {

enum class plane_side : std::uint8_t {
    negative,
    positive,
};

// El lado que corresponde a una distancia con signo. El 0 exacto cuenta como positivo: es como
// correr el plano una distancia infinitesimal, menor que cualquier float, para que ningún
// vértice quede encima (Edelsbrunner y Mücke, Simulation of Simplicity, 1990). Con solo dos
// respuestas no hay casos de "vértice sobre el plano" ni de "arista sobre el plano", y no hace
// falta una tolerancia.
[[nodiscard]] constexpr plane_side side_of(float signed_distance) {
    return signed_distance >= 0.0F ? plane_side::positive : plane_side::negative;
}

// La distancia con signo de cada vértice al plano, en metros, en paralelo a los vértices de la
// malla. Las copias de un vértice en una costura tienen la misma, bit a bit.
struct signed_distances {
    core::fixed_vector<float> m_values;
};

// Mide una sola vez cada vértice soldado, y sus copias toman ese valor.
[[nodiscard]] signed_distances classify_vertices(const sliceable_mesh &mesh,
                                                 const core::plane &plane, core::arena &out);

} // namespace mz::slicing
