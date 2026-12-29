#pragma once

// El tercer paso del corte: encadenar los segmentos de la sección en contornos, las vueltas
// cerradas que después se tapan.
//
// Donde termina un segmento empieza otro, y los dos nombran ese punto por su número, que es el
// de su arista soldada. Nunca se comparan posiciones: cuando el plano pasa justo por un vértice,
// varios puntos distintos caen en el mismo lugar, bit a bit, y por posición no se sabría cuál
// sigue.
//
// Por qué siempre termina: antes de caminar se comprueba que en cada punto empiece un solo
// segmento y termine un solo segmento. Entonces "el que sigue" es una permutación de los
// segmentos, y toda permutación es un conjunto de ciclos separados: desde cualquiera se vuelve a
// él, sin pasar dos veces por otro. Si la comprobación falla, no se camina.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/result.h"
#include "mz/core/scratch.h"
#include "mz/slicing/mesh.h"
#include "mz/slicing/section.h"

#include <cstdint>

namespace mz::slicing {

// Una vuelta cerrada: `m_count` segmentos seguidos de section_contours::m_segments, desde
// `m_first`. Cada uno empieza donde termina el anterior, y el primero, donde termina el último.
//
// Puede tener puntos alineados o repetidos, y hasta área cero, si el plano roza un vértice. No se
// quitan: la piel ya usa esos puntos, y una tapa que se los salte deja una grieta.
struct contour {
    std::uint32_t m_first = 0;
    std::uint32_t m_count = 0;
    // La cáscara que cortó. Una cáscara puede dar varios contornos (una dona da dos), pero un
    // contorno nunca pasa de una cáscara a otra.
    std::uint32_t m_shell = 0;
};

struct section_contours {
    // Los mismos segmentos de la sección, un contorno después del otro.
    core::fixed_vector<cut_segment> m_segments;
    // En el orden de los triángulos: cada contorno empieza en el primero de sus segmentos que
    // aparece en la sección.
    core::fixed_vector<contour> m_contours;
};

// Un punto donde la línea se rompe: no empieza ahí un solo segmento, o no termina uno solo. Pasa
// si a la malla le falta un triángulo de esa arista, si tiene más de dos, o si dos vecinos miran
// hacia lados opuestos. El cocinador rechaza esas mallas, así que es un error de la malla o del
// cocinador, no del tajo.
struct open_contour {
    // El primero de esos puntos, por su número en la sección. Su cut_point dice qué arista es.
    std::uint32_t m_point = 0;
};

// Los contornos de la sección, en `out`. Vacío si la sección está vacía. Con un error, no deja
// nada en `out`. `scratch` es para saber qué segmento sigue a cada punto.
[[nodiscard]] core::result<section_contours, open_contour>
chain_contours(const sliceable_mesh &mesh, const mesh_section &section, core::arena &out,
               core::scratch_arenas &scratch);

} // namespace mz::slicing
