#pragma once

// Llenar un polígono con triángulos, cortando orejas (Eberly, Triangulation by Ear Clipping).
//
// Una oreja es una esquina convexa cuyo triángulo, el que forma con sus dos vecinos, no tiene
// ningún otro punto del polígono. Cortarla quita un punto y deja un polígono más chico, así que
// se repite hasta que quedan tres. Un polígono simple (que no se cruza) de más de tres puntos
// tiene siempre al menos dos (Meisters, Polygons Have Ears, 1975).
//
// Los contornos del corte no siempre son simples, y a veces hay que cortar una esquina que no es
// una oreja: una **oreja forzada**. Hay dos casos:
//
//   - el plano pasa por un vértice de la malla, y varios puntos caen en el mismo lugar. Los
//     repetidos se cortan primero, con un triángulo sin área, que no cambia la forma;
//   - no queda ninguna oreja (todos los puntos en una línea, o un polígono que se cruza). Se corta
//     la esquina de menor área, la que menos cambia la forma.
//
// Cada corte quita un punto, sea buena o mala la oreja, y por eso el resultado siempre usa todas
// las aristas del polígono: puede quedar un triángulo sin área, pero nunca una abertura.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/scratch.h"
#include "mz/core/vec.h"

#include <array>
#include <cstdint>
#include <span>

namespace mz::slicing {

struct triangulation {
    // Dos menos que los puntos. Cada triángulo nombra los suyos por su lugar en el polígono, y
    // gira igual que él.
    core::fixed_vector<std::array<std::uint32_t, 3>> m_triangles;
    // Cuántas orejas se forzaron: 0 en un polígono simple, salvo por el redondeo.
    std::uint32_t m_forced_ears = 0;
};

// Triangula el polígono que forman `points`, en orden y al menos tres. Puede girar en cualquiera
// de los dos sentidos, y tener puntos alineados o repetidos, o área cero: ninguno se quita.
// El resultado va en `out`; `scratch` es para la lista de los puntos que quedan.
[[nodiscard]] triangulation triangulate_polygon(std::span<const core::vec2> points,
                                                core::arena &out, core::scratch_arenas &scratch);

} // namespace mz::slicing
