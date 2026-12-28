#pragma once

// Lo que el cocinador le prepara al corte para cada malla que se corta.
//
// glTF repite un vértice en cada costura: si dos caras vecinas tienen otra normal u otra UV
// en la misma esquina, esa esquina son dos vértices, y los triángulos de los dos lados no
// comparten ningún índice. El corte necesita saber que son vecinos, y lo sabe por el índice
// soldado, no comparando posiciones en pleno juego.

#include "mz/cooker/error.h"
#include "mz/core/mesh_format.h"
#include "mz/core/result.h"

#include <cstdint>
#include <span>
#include <vector>

namespace mz::cooker {

// El índice soldado: para cada vértice, el primero (el de menor índice) con la misma posición
// bit a bit. Un vértice sin repetir apunta a sí mismo.
//
// Sin tolerancia: dos puntos muy cercanos de piezas distintas no se sueldan. La posición tiene
// que venir sin ceros negativos (los quita gltf_to_engine), porque −0.0 y +0.0 tienen bits
// distintos.
[[nodiscard]] std::vector<std::uint32_t>
weld_positions(std::span<const core::mesh_vertex> vertices);

// Las cáscaras de una malla: sus partes conexas. Un personaje suele ser varias piezas cerradas
// que se superponen sin estar unidas (el torso, un ojo, una placa de armadura), y el corte
// trata cada una por separado: un contorno es de una sola cáscara.
struct mesh_shells {
    // Para cada vértice (todos, no solo los soldados), el número de su cáscara. Los tres
    // vértices de un triángulo son siempre de la misma, así que la cáscara de un triángulo es
    // la de cualquiera de ellos.
    std::vector<std::uint32_t> m_vertex_shells;
    std::uint32_t m_count = 0;
};

// Dos triángulos están en la misma cáscara si comparten un vértice soldado, directamente o a
// través de otros triángulos. Alcanza con un vértice: dos piezas que se tocan justo en una
// esquina son una sola cáscara.
//
// Las cáscaras se numeran desde 0, en el orden en que aparecen al recorrer los triángulos, así
// que la misma malla da siempre los mismos números. Todo vértice tiene que estar en algún
// triángulo, porque uno sin usar no es de ninguna cáscara; si no, aborta.
[[nodiscard]] mesh_shells find_shells(std::span<const std::uint32_t> indices,
                                      std::span<const std::uint32_t> weld);

// Todo lo que el corte necesita de una malla y no está en sus vértices ni en sus índices.
struct slicing_data {
    std::vector<std::uint32_t> m_weld;
    mesh_shells m_shells;
};

// Revisa que la malla se pueda cortar y calcula sus datos. Falla si tiene más de
// core::mesh_max_sliced_vertices vértices, si alguno no lo usa ningún triángulo o si no pasa los
// chequeos de mz/cooker/manifold.h. Da el primer error, en este orden: el límite de vértices, las
// posiciones, los vértices sin uso, los triángulos sin área, las aristas y la orientación de las
// cáscaras. El error no lleva el objeto (m_object): esta función no sabe de qué malla son los
// vértices, y lo agrega quien la llama.
[[nodiscard]] core::result<slicing_data, cook_error>
make_slicing_data(std::span<const core::mesh_vertex> vertices,
                  std::span<const std::uint32_t> indices);

} // namespace mz::cooker
