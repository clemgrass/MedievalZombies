#pragma once

// Lo que file_windows.cpp le presta a embedded_package_windows.cpp: Windows da la ruta del
// ejecutable en UTF-16, y pasarla a UTF-8 para volver a convertirla no serviría de nada.

#include "mz/platform/file.h"

#include <cstddef>

namespace mz::platform::detail {

// La ruta más larga que se acepta, con su '\0'. Es la misma que en Linux (PATH_MAX). Cabe en la
// pila: abrir un archivo no pide memoria.
inline constexpr std::size_t max_path_length = 4096;

// open_file(), con la ruta en UTF-16.
[[nodiscard]] file open_wide(const wchar_t *path);

} // namespace mz::platform::detail
