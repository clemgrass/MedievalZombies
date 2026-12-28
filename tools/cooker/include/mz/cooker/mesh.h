#pragma once

// El cocinado de una malla estática: lee un glTF, lo valida, pasa sus ejes a los del engine
// y lo escribe como asset de malla (mz/core/mesh_format.h).
//
//   const auto cooked = cook_mesh("modelos/cubo.glb", "modelos/cubo.mzasset");
//   if (!cooked) {
//       // format_error(…, cooked.error()) dice qué falló y en qué objeto.
//   }
//
// Una malla estática es un glTF con un solo nodo con malla, sin esqueleto y sin
// transformación (en el origen, sin rotar ni escalar): el modelo se arma en Blender alrededor
// del origen. Cada primitiva necesita triángulos con índices, y posiciones, normales y UV en
// float.

#include "mz/cooker/error.h"
#include "mz/cooker/slicing.h"
#include "mz/core/mesh_format.h"
#include "mz/core/result.h"
#include "mz/core/vec.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace mz::cooker {

// Una malla ya convertida a los ejes del engine, antes de escribirla. Las primitivas de glTF
// quedan juntas en un solo buffer de vértices y uno de índices, y cada una es una submalla.
struct mesh_data {
    std::vector<core::mesh_vertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    std::vector<core::mesh_submesh> m_submeshes;
    // El nodo de glTF (el objeto de Blender): lo nombran los errores que aparecen después de
    // leer el archivo. No va al asset.
    std::string m_object;
};

// De los ejes de glTF a los del engine: un giro de 180° sobre Y, (x, y, z) → (−x, y, −z).
// Los dos usan mano derecha e Y arriba, pero un modelo de glTF mira hacia +Z y uno del engine
// hacia −Z. Es un giro y no un espejo (determinante +1), así que el orden de los vértices de
// cada triángulo no cambia. Vale para posiciones y para normales.
//
// Ningún cero sale negativo: el índice soldado (mz/cooker/slicing.h) compara posiciones bit a
// bit, y −0.0 y +0.0 tienen bits distintos. Por eso se resta desde 0 en vez de negar
// (0 − 0 = +0, pero −(0) = −0), y se suma 0 en Y (−0 + 0 = +0). No se puede simplificar: con
// cualquier otro valor da lo mismo, pero no con el cero.
[[nodiscard]] constexpr core::vec3 gltf_to_engine(core::vec3 v) {
    return {0.0F - v.m_x, v.m_y + 0.0F, 0.0F - v.m_z};
}

// De los ejes del engine a los de Blender (Z arriba), para que un mensaje de error diga la
// posición que se busca en Blender. Deshace gltf_to_engine y el paso de Z arriba a Y arriba del
// exportador, (x, y, z) → (x, z, −y): los dos juntos llevan (x, y, z) a (−x, z, y), y esto lo
// devuelve. Resta desde 0 para no escribir un "-0".
[[nodiscard]] constexpr core::vec3 engine_to_blender(core::vec3 v) {
    return {0.0F - v.m_x, v.m_z, v.m_y};
}

[[nodiscard]] core::result<mesh_data, cook_error> read_gltf_mesh(const std::string &path);

// El asset de malla, con sus cinco secciones: vértices, índices, submallas, índice soldado y
// cáscaras.
[[nodiscard]] std::vector<std::byte> mesh_asset(const mesh_data &mesh, const slicing_data &slicing);

// Lee `input`, lo convierte, le calcula los datos del corte (hoy, toda malla estática se trata
// como cortable: la marca que las distingue llega con las mallas con esqueleto) y escribe el
// asset en `output` (con write_file_atomic). Si algo falla, `output` queda como estaba.
[[nodiscard]] core::result<std::monostate, cook_error> cook_mesh(const std::string &input,
                                                                 const std::string &output);

} // namespace mz::cooker
