#pragma once

// Lo que comparten las búsquedas del paquete en un ELF (embedded_package_linux.cpp) y en un PE
// (pe_package.cpp). Nada de lo que dice el ejecutable se cree sin revisar: cada lectura pasa por
// read_file_at, que no sale del archivo, y el tramo que se devuelve se compara con su tamaño.

#include "mz/platform/file.h"

#include <cstdint>
#include <span>
#include <type_traits>

namespace mz::platform::detail {

inline file failed(file_error error) { return {.m_error = error}; }

// Los bytes del archivo caen directo sobre `out`. Eso solo vale con un tipo trivialmente copiable:
// con otro sería comportamiento indefinido, y el requires no lo deja compilar.
template <typename T>
    requires std::is_trivially_copyable_v<T>
[[nodiscard]] file_error read_struct(const file &source, std::uint64_t offset, T &out) {
    return read_file_at(source, offset, std::as_writable_bytes(std::span{&out, 1}));
}

// El tramo [start, start + size) del ejecutable, o end_of_file si no cabe en él. Comparte su
// descriptor: se cierra uno solo de los dos.
inline file section_of(const file &executable, std::uint64_t start, std::uint64_t size) {
    // Con una resta y no con start + size, que puede pasar de 2^64 y dar la vuelta.
    if (start > executable.m_size || size > executable.m_size - start) {
        return failed(file_error::end_of_file);
    }
    return {.m_handle = executable.m_handle, .m_start = start, .m_size = size};
}

} // namespace mz::platform::detail
