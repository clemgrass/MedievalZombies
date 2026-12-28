#pragma once

// El segundo paso del corte: la sección, es decir, la línea que el plano dibuja sobre la malla.
//
// Cada triángulo que cruza el plano aporta un segmento, y cada segmento une dos puntos de corte,
// uno por cada arista cruzada. Los puntos se numeran 0, 1, 2… en el orden de los triángulos, y
// los segmentos los nombran por su número: encadenarlos en contornos es seguir números, sin
// comparar posiciones.
//
// Aquí no se parte nada. Los contornos se pueden armar y revisar antes de tocar un triángulo.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/scratch.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/mesh.h"

#include <cstdint>

namespace mz::slicing {

// Donde el plano cruza una arista soldada. Hay uno solo por arista: los dos triángulos que la
// comparten, y los dos lados de una costura, usan el mismo.
struct cut_point {
    // Los extremos de la arista, como vértices soldados: m_low < m_high.
    std::uint32_t m_low = 0;
    std::uint32_t m_high = 0;
    // Dónde está el punto sobre la arista: 0 en m_low y 1 en m_high. Se mide siempre desde el
    // extremo de menor índice. Los dos triángulos recorren la arista en sentidos opuestos, y
    // interpolar desde el otro extremo puede dar una posición distinta en los últimos bits.
    float m_t = 0.0F;
    core::vec3 m_position;
};

// Lo que aporta un triángulo cruzado, orientado: va desde el punto donde el borde del triángulo
// baja del lado positivo al negativo hasta el punto donde vuelve a subir. El triángulo vecino
// recorre la arista compartida al revés, así que donde uno termina, el otro empieza. En una
// malla cerrada, cada punto es el comienzo de un segmento y el final de otro.
//
// Con triángulos antihorarios vistos desde afuera, un contorno exterior queda antihorario visto
// desde el lado positivo del plano.
struct cut_segment {
    // Números de puntos de corte.
    std::uint32_t m_from;
    std::uint32_t m_to;
    // El triángulo de la malla que lo aporta.
    std::uint32_t m_triangle;
};

struct mesh_section {
    core::fixed_vector<cut_point> m_points;
    // En el orden de los triángulos de la malla.
    core::fixed_vector<cut_segment> m_segments;
};

// La sección de la malla, en `out`. Vacía si el plano no la cruza. `scratch` es para la tabla
// que dice si una arista ya tiene su punto.
[[nodiscard]] mesh_section find_section(const sliceable_mesh &mesh,
                                        const signed_distances &distances, core::arena &out,
                                        core::scratch_arenas &scratch);

} // namespace mz::slicing
