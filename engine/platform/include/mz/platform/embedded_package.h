#pragma once

// El paquete de recursos que va dentro del ejecutable, en su propia sección. Aquí solo se
// encuentra: qué hay adentro lo sabe mz/core/package_format.h.
//
//   const file package = open_own_package();
//   if (package.m_error == file_error::none) {
//       // read_file_at(package, 0, …) lee desde el primer byte del paquete.
//       close_file(package);
//   }
//
// La sección también queda mapeada en memoria, pero nadie la lee desde ahí: cada página que se
// toca por primera vez espera al disco, y esa espera caería en cualquier parte del frame. Con
// read_file_at, quien lee elige cuándo esperar y dónde quedan los bytes.

#include "mz/platform/file.h"

namespace mz::platform {

// Abre el paquete del ejecutable que está corriendo. Lo que devuelve es un tramo del archivo:
// empieza en la sección y mide lo que ella. Se cierra con close_file(), como cualquier otro.
//
// Los errores son los de open_file() y estos:
//   not_an_executable   no es un ejecutable de este sistema
//   package_not_found   es un ejecutable, pero no lleva el paquete
//   end_of_file         está truncado
[[nodiscard]] file open_own_package();

// Lo mismo, con el ejecutable que está en `path`.
[[nodiscard]] file open_embedded_package(const char *path);

} // namespace mz::platform
