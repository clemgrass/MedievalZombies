// Solo se compila con MZ_FUNCTION_TRACE (engine/core/CMakeLists.txt). No definir nada más aquí:
// tests/core/zone_trace_test.cpp reemplaza la función entera al enlazar.

#include "mz/core/zone.h"

#include <source_location>

namespace mz::core::detail {

// Nadie lee la traza todavía. La va a llenar el verificador que compara el orden de las llamadas
// con el de los diagramas (fila CI8 de docs/plans/roadmap.md), sin tocar ninguna función anotada.
void trace_function(const std::source_location & /*where*/) {}

} // namespace mz::core::detail
