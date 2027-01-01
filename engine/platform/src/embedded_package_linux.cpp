#include "mz/platform/embedded_package.h"

#include <elf.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace mz::platform {
namespace {

// Con su '\0': así, ".mzpak2" no es el paquete. Lo escribe cmake/mz_package.S.in.
constexpr std::string_view section_name{".mzpak\0", 7};

// Los primeros bytes de un ELF de 64 bits: la firma y la clase.
constexpr std::array<unsigned char, 5> elf64_signature{ELFMAG0, ELFMAG1, ELFMAG2, ELFMAG3,
                                                       ELFCLASS64};

template <typename T> file_error read_struct(const file &source, std::uint64_t offset, T &out) {
    return read_file_at(source, offset, std::as_writable_bytes(std::span{&out, 1}));
}

file failed(file_error error) { return {.m_error = error}; }

// La sección del paquete dentro de un ejecutable ya abierto. Un ELF guarda al final una tabla
// con una entrada por sección: dónde está, cuánto mide y en qué byte de la sección de los
// nombres empieza el suyo.
//
//   cabecera ──e_shoff──▶ tabla de secciones ──[e_shstrndx]──▶ sección de los nombres
//                                  │                                     │
//                                  └── sh_offset, sh_size ◀── sh_name ───┘ ".mzpak"
//
// Nada de lo que dice el archivo se cree sin revisar: cada lectura pasa por read_file_at, que no
// sale del archivo, y el tramo que se devuelve se compara con su tamaño.
file find_package(const file &executable) {
    Elf64_Ehdr header{};
    if (const file_error error = read_struct(executable, 0, header); error != file_error::none) {
        return failed(error);
    }
    if (!std::ranges::equal(elf64_signature,
                            std::span{header.e_ident}.first<elf64_signature.size()>())) {
        return failed(file_error::not_an_executable);
    }
    const auto read_section = [&](std::uint64_t index, Elf64_Shdr &out) {
        return read_struct(executable, header.e_shoff + (index * sizeof(Elf64_Shdr)), out);
    };

    // Sin tabla, el índice y el offset son 0 y esto lee la cabecera como si fuera una sección. No
    // importa: después no hay ninguna que recorrer.
    Elf64_Shdr names{};
    if (const file_error error = read_section(header.e_shstrndx, names);
        error != file_error::none) {
        return failed(error);
    }
    for (std::uint64_t i = 0; i < header.e_shnum; ++i) {
        Elf64_Shdr section{};
        if (const file_error error = read_section(i, section); error != file_error::none) {
            return failed(error);
        }
        // En lo que queda de la tabla de nombres no cabe el que se busca.
        if (section.sh_name > names.sh_size ||
            names.sh_size - section.sh_name < section_name.size()) {
            continue;
        }
        std::array<char, section_name.size()> name{};
        if (const file_error error =
                read_struct(executable, names.sh_offset + section.sh_name, name);
            error != file_error::none) {
            return failed(error);
        }
        if (!std::ranges::equal(name, section_name)) {
            continue;
        }
        if (section.sh_offset > executable.m_size ||
            section.sh_size > executable.m_size - section.sh_offset) {
            return failed(file_error::end_of_file);
        }
        return {.m_handle = executable.m_handle,
                .m_start = section.sh_offset,
                .m_size = section.sh_size};
    }
    return failed(file_error::package_not_found);
}

} // namespace

// El enlace apunta siempre al archivo que se está ejecutando, aunque lo hayan movido o
// reemplazado. argv[0], en cambio, es lo que escribió quien lo lanzó.
file open_own_package() { return open_embedded_package("/proc/self/exe"); }

file open_embedded_package(const char *path) {
    const file executable = open_file(path);
    if (executable.m_error != file_error::none) {
        return executable;
    }
    const file package = find_package(executable);
    if (package.m_error != file_error::none) {
        close_file(executable);
    }
    return package;
}

} // namespace mz::platform
