#pragma once

// cut_mesh: el corte entero, de la malla y el plano a los pedazos. Corre los seis pasos en orden:
//
//   clasificar → sección → contornos → partir triángulos → tapas → pedazos
//
//   const auto cut = cut_mesh(mesh, plane, step_memory, scratch);
//   if (cut) {
//       for (const piece &one : cut.value().m_pieces) { ... } // ninguno: el plano no la tocó
//   }
//
// Los contornos se revisan antes de partir nada: si la malla está abierta, el corte se detiene ahí.

#include "mz/core/arena.h"
#include "mz/core/plane.h"
#include "mz/core/result.h"
#include "mz/core/scratch.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/mesh.h"
#include "mz/slicing/pieces.h"

#include <variant>

namespace mz::slicing {

// Los dos son errores de la malla, no del tajo.
using cut_error = std::variant<open_contour, oversized_piece>;

// Los pedazos de la malla, en `out`. `by` está en el espacio de la malla (core::to_local). Vacío si
// el plano no la cruza. Lo que ocupan los pasos de en medio va a `scratch` y se devuelve al
// terminar. Con un error, no deja nada en `out`.
[[nodiscard]] core::result<mesh_pieces, cut_error> cut_mesh(const sliceable_mesh &mesh,
                                                            const core::plane &by, core::arena &out,
                                                            core::scratch_arenas &scratch);

} // namespace mz::slicing
