#pragma once

// Leer archivos: abrir, leer un tramo y cerrar. Es lo único de los archivos que sabe del
// sistema operativo; qué hay adentro (un asset, un paquete) lo saben las capas de arriba.
//
//   const file source = open_file("assets/models/room.mzasset");
//   if (source.m_error != file_error::none) {
//       // No existe, o no se pudo abrir: no hay nada que cerrar.
//   }
//   const file_error error = read_file_at(source, 0, bytes);
//   close_file(source);
//
// Los errores vuelven como un valor y no como un core::result: result vive en engine/core,
// que está encima de platform. El cargador (engine/resources) los convierte.
//
// Todas las llamadas esperan al disco. El hilo principal solo puede usarlas antes del primer
// frame, cuando todavía no hay nada que cortar.

#include <cstddef>
#include <cstdint>
#include <span>

namespace mz::platform {

enum class file_error : std::uint8_t {
    none,
    not_found,
    // La ruta existe, pero es una carpeta o un dispositivo.
    not_a_file,
    // El sistema no lo dejó abrir: sin permiso, demasiados archivos abiertos, una ruta
    // demasiado larga.
    open_failed,
    // El archivo termina antes que el tramo pedido.
    end_of_file,
    // El sistema falló al leer.
    read_failed,
    // Los dos de mz/platform/embedded_package.h.
    not_an_executable,
    package_not_found,
};

// Un archivo abierto para leer, o un tramo de uno. Es un dato plano, sin dueño: quien lo abrió
// lo cierra con close_file(). Si m_error no es none, no hay nada abierto.
struct file {
    // Lo que da el sistema operativo: en Linux, el descriptor. intptr_t, y no int, porque
    // un HANDLE de Windows es un puntero.
    std::intptr_t m_handle = -1;
    // Dónde empieza el tramo dentro del archivo. Es 0 salvo en el paquete que va dentro del
    // ejecutable.
    std::uint64_t m_start = 0;
    // Cuánto mide el tramo, en bytes: si es el archivo entero, su tamaño al abrirlo.
    std::uint64_t m_size = 0;
    file_error m_error = file_error::none;
};

[[nodiscard]] file open_file(const char *path);

// Llena `out` con los bytes que empiezan en `offset`, contado desde el inicio del tramo. Pedir
// más allá de m_size es end_of_file, aunque el archivo siga: lo que viene después es de otro.
// No hay cursor: el offset va en cada llamada, así que dos lecturas del mismo archivo no se
// estorban. Si devuelve un error, lo que quedó en `out` no sirve.
[[nodiscard]] file_error read_file_at(const file &source, std::uint64_t offset,
                                      std::span<std::byte> out);

// Cierra el archivo. Uno que no está abierto (falló al abrir, o ya se cerró) es un error del
// programador: escribe el error del sistema en stderr y aborta.
void close_file(const file &source);

} // namespace mz::platform
