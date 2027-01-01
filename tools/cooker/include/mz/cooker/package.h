#pragma once

// Juntar los recursos ya cocinados en un paquete (mz/core/package_format.h). Lo llama mz_pack.
//
// Es una biblioteca aparte de la que cocina (tools_cooker): si fuera la misma, cambiar cómo se
// arma el paquete haría recocinar todos los modelos.

#include "mz/cooker/error.h"
#include "mz/core/result.h"

#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace mz::cooker {

// Lee `folder`/nombre por cada nombre, y escribe en `output` el paquete con todos, en ese orden
// (con write_file_atomic). El mismo orden y los mismos archivos dan siempre los mismos bytes. Si
// un archivo no se puede leer, `output` queda como estaba.
//
// No mira qué hay en cada recurso: eso lo valida el juego al cargarlo. Los nombres los escribe el
// build, así que uno inválido o repetido es un bug, y aborta (core::write_package).
[[nodiscard]] core::result<std::monostate, cook_error>
pack_files(const std::string &output, const std::string &folder,
           std::span<const std::string_view> names);

} // namespace mz::cooker
