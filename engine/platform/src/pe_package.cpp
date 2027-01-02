#include "mz/platform/pe_package.h"

#include "package_section.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace mz::platform::detail {
namespace {

// Las cabeceras, como las define la especificación de PE. Son propias y no las de windows.h para
// que este archivo compile en los dos sistemas. Sus campos caen alineados, así que se leen del
// archivo tal cual: los tamaños lo comprueban.

// Todo .exe empieza con la cabecera de MS-DOS. De ella solo importa dónde está la de verdad.
struct dos_header {
    std::array<char, 2> m_signature;
    std::array<std::uint16_t, 29> m_unused;
    std::uint32_t m_pe_start;
};
static_assert(sizeof(dos_header) == 64);

struct pe_header {
    std::array<char, 4> m_signature;
    std::uint16_t m_machine;
    std::uint16_t m_section_count;
    std::uint32_t m_timestamp;
    std::uint32_t m_symbol_table_start;
    std::uint32_t m_symbol_count;
    std::uint16_t m_optional_header_size;
    std::uint16_t m_flags;
};
static_assert(sizeof(pe_header) == 24);

struct section_header {
    std::array<char, 8> m_name;
    std::uint32_t m_virtual_size;
    std::uint32_t m_virtual_address;
    std::uint32_t m_raw_size;
    std::uint32_t m_raw_start;
    std::uint32_t m_relocations_start;
    std::uint32_t m_line_numbers_start;
    std::uint16_t m_relocation_count;
    std::uint16_t m_line_number_count;
    std::uint32_t m_flags;
};
static_assert(sizeof(section_header) == 40);

constexpr std::string_view dos_signature{"MZ"};
constexpr std::string_view pe_signature{"PE\0\0", 4};
// El nombre va dentro de la entrada, en 8 bytes que se completan con ceros.
constexpr std::string_view section_name{".mzpak\0\0", 8};

} // namespace

// Un PE no tiene una tabla de nombres aparte, como el ELF: cada entrada trae el suyo.
//
//   cabecera de MS-DOS ──m_pe_start──▶ cabecera PE │ cabecera opcional │ tabla de secciones
//                                                                              │
//                                    ".mzpak" ◀── m_raw_start, m_virtual_size ─┘
//
// La cabecera opcional mide distinto en 32 y en 64 bits, pero su tamaño está en la cabecera PE, y
// lo que sigue es igual en los dos.
file find_pe_package(const file &executable) {
    dos_header dos{};
    if (const file_error error = read_struct(executable, 0, dos); error != file_error::none) {
        return failed(error);
    }
    if (!std::ranges::equal(dos.m_signature, dos_signature)) {
        return failed(file_error::not_an_executable);
    }
    pe_header header{};
    if (const file_error error = read_struct(executable, dos.m_pe_start, header);
        error != file_error::none) {
        return failed(error);
    }
    if (!std::ranges::equal(header.m_signature, pe_signature)) {
        return failed(file_error::not_an_executable);
    }

    const std::uint64_t table =
        std::uint64_t{dos.m_pe_start} + sizeof(pe_header) + header.m_optional_header_size;
    for (std::uint64_t i = 0; i < header.m_section_count; ++i) {
        section_header section{};
        if (const file_error error =
                read_struct(executable, table + (i * sizeof(section_header)), section);
            error != file_error::none) {
            return failed(error);
        }
        if (!std::ranges::equal(section.m_name, section_name)) {
            continue;
        }
        // m_raw_size es lo que ocupa en el archivo, con el relleno que pide la alineación, y
        // m_virtual_size, lo que mide de verdad. Si mide más de lo que ocupa, al resto lo
        // pondría Windows en cero al cargarla: en el archivo no está.
        if (section.m_virtual_size > section.m_raw_size) {
            return failed(file_error::end_of_file);
        }
        return section_of(executable, section.m_raw_start, section.m_virtual_size);
    }
    return failed(file_error::package_not_found);
}

} // namespace mz::platform::detail
