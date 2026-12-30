#pragma once

// mesh_view: una malla cocinada (mesh_format.h), con cada sección ya en su tipo. La usan el
// renderer, que la sube a la GPU, y el corte.
//
//   const auto mesh = read_mesh(asset);
//   if (!mesh) {
//       // El asset no es una malla, o está rota: mesh.error() dice por qué.
//   }
//   draw(mesh.value().m_vertices, mesh.value().m_indices);
//
// read_asset revisa que cada sección caiga dentro del archivo, pero no sabe qué trae. Aquí se
// revisa el contenido, sobre todo que ningún índice apunte después del último vértice: la GPU
// leería fuera del buffer. Se paga una vez, al cargar, y recorre todos los índices.
//
// Que la malla tenga sentido (que sea cerrada, que las cáscaras no tengan huecos en su
// numeración) no se revisa: lo garantiza el cocinador, y una malla así de rota se ve mal, pero no
// lee memoria ajena.

#include "mz/core/asset_format.h"
#include "mz/core/mesh_format.h"
#include "mz/core/result.h"

#include <cstdint>
#include <span>

namespace mz::core {

// Apunta a los bytes del asset, que tienen que vivir más.
struct mesh_view {
    std::span<const mesh_vertex> m_vertices;
    // Tres por triángulo.
    std::span<const std::uint32_t> m_indices;
    std::span<const mesh_submesh> m_submeshes;
    // Uno por vértice, los dos.
    std::span<const std::uint32_t> m_weld;
    std::span<const std::uint32_t> m_shells;
};

enum class mesh_error : std::uint8_t {
    not_a_mesh,      // el asset es de otro tipo
    missing_section, // falta una de las cinco secciones
    // Una sección vacía, con su último elemento cortado o de otro largo que el que le toca: tres
    // índices por triángulo, y un número por vértice en las del corte.
    bad_section_size,
    index_out_of_range,   // un índice, soldado o cáscara que pasa del último vértice
    submesh_out_of_range, // una submalla que pasa del último índice
};

[[nodiscard]] result<mesh_view, mesh_error> read_mesh(const asset_view &asset);

} // namespace mz::core
