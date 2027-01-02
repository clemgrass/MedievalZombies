#pragma once

// La búsqueda del paquete en un ejecutable de Windows (PE). Solo el juego de Windows la usa,
// pero no llama a nada de Windows y se compila también en Linux: así la prueban los tests de
// cada PR, con ASan y cobertura. Está entre los headers públicos solo para que esos tests la vean.
// El resto del código usa mz/platform/embedded_package.h.

#include "mz/platform/file.h"

namespace mz::platform::detail {

// El tramo de la sección .mzpak dentro de un ejecutable ya abierto. Comparte su descriptor: el
// ejecutable lo cierra quien llama, también si vuelve un error. Los errores son los de
// open_own_package().
[[nodiscard]] file find_pe_package(const file &executable);

} // namespace mz::platform::detail
