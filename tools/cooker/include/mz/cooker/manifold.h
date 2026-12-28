#pragma once

// Los chequeos que una malla tiene que pasar para que el corte la pueda partir. El principal:
// cada cáscara es cerrada y manifold, es decir, cada arista soldada es de exactamente dos
// triángulos, que la recorren en sentidos opuestos.
//
// El corte arma sus contornos pasando de un triángulo al vecino por la arista que comparten. Con
// un agujero, el contorno queda abierto y no hay tapa que lo cierre; con tres caras en una
// arista, no se sabe por cuál seguir.
//
// Ninguno repara la malla: el build falla, y el modelo se arregla en Blender. Por eso cada error
// dice cuántos defectos hay de ese tipo y dónde está el primero, en los ejes de Blender. Todos
// miran la malla entera, no cada submalla: el material parte el dibujo, no la pieza.
//
// Van en el orden de este archivo, porque cada uno supone que los anteriores pasaron
// (make_slicing_data los llama así). Los errores no llevan el objeto (m_object): lo agrega quien
// los llama. "El primero" es siempre el mismo para la misma malla.

#include "mz/cooker/error.h"
#include "mz/cooker/slicing.h"
#include "mz/core/mesh_format.h"
#include "mz/core/result.h"

#include <cstdint>
#include <span>
#include <variant>

namespace mz::cooker {

using check_result = core::result<std::monostate, cook_error>;

// Ninguna posición tiene un NaN ni un infinito (non_finite_position). Va antes que cualquier
// cuenta: comparar con NaN siempre da falso, y un vértice roto pasaría por otro error.
[[nodiscard]] check_result check_positions(std::span<const core::mesh_vertex> vertices);

// Ningún triángulo tiene área cero (degenerate_triangle): ni dos vértices en el mismo punto, ni
// los tres alineados. Es cero exacto, sin un área mínima: un triángulo muy fino es válido.
[[nodiscard]] check_result check_triangles(std::span<const core::mesh_vertex> vertices,
                                           std::span<const std::uint32_t> indices);

// Cada arista soldada es de dos triángulos con sentidos opuestos. Si hay varios defectos, gana
// la causa antes que el síntoma, porque un triángulo de más también deja aristas abiertas:
//
//   1. non_manifold_edge     tres triángulos o más
//   2. inconsistent_winding  dos, en el mismo sentido: uno de los dos está al revés
//   3. open_edge             uno solo: un agujero
//
// Dos piezas que se tocan solo en un vértice pasan: todas sus aristas cumplen, y los contornos
// del corte cierran igual.
[[nodiscard]] check_result check_edges(std::span<const core::mesh_vertex> vertices,
                                       std::span<const std::uint32_t> indices,
                                       std::span<const std::uint32_t> weld,
                                       const mesh_shells &shells);

// Las caras de cada cáscara miran hacia afuera (inverted_shell). check_edges no lo ve: con todas
// las caras al revés, los vecinos siguen de acuerdo entre sí. Lo dice el volumen con signo, que
// es positivo si miran hacia afuera, negativo si miran hacia adentro, y cero en una lámina de
// dos caras, que tampoco se acepta.
//
// El límite: se mide la cáscara entera, y dos piezas que se tocan en un vértice son una sola. Si
// la más chica está al revés, el volumen de la grande la tapa y el error no sale.
[[nodiscard]] check_result check_shell_orientation(std::span<const core::mesh_vertex> vertices,
                                                   std::span<const std::uint32_t> indices,
                                                   const mesh_shells &shells);

} // namespace mz::cooker
