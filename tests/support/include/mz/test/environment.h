#pragma once

// Las variables de entorno del propio proceso, y la pantalla y la ventana de los tests. Cada
// sistema tiene su versión en src/system_<sistema>.cpp.

#include <cstdint>

namespace mz::test {

// Define la variable, pisando el valor que tuviera. false si no se pudo.
bool set_env(const char *name, const char *value);

// La borra. Que no exista no es un error.
bool unset_env(const char *name);

// Prepara las ventanas y Vulkan para los tests, antes de iniciar SDL. false si no se pudo.
//
//   Linux     ventanas de verdad sin pantalla (el driver offscreen de SDL), y lavapipe, el driver
//             de Vulkan por software de Mesa.
//   Windows   nada: las ventanas son las del sistema. La pantalla virtual y lavapipe los pone
//             quien corre los tests (el preset cd-windows-debug y tools/cd/build.sh).
bool prepare_display();

// Deja la ventana abierta con este tamaño, en píxeles y sin contar el borde. false si no se pudo.
// Va antes de crear o recrear un swapchain de otro tamaño que el de la ventana.
//
//   Linux     nada: la ventana offscreen no le da un tamaño a Vulkan, y vale el que pide el test.
//   Windows   cambia la ventana de verdad, porque el swapchain toma el tamaño de ella.
bool resize_window(std::uint32_t width, std::uint32_t height);

} // namespace mz::test
