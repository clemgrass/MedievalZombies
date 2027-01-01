// La búsqueda del paquete en un ejecutable de Windows. Corre también en Linux: el lector no usa
// nada de Windows, así que aquí lo prueban ASan y la cobertura.

#include "mz/platform/file.h"
#include "mz/platform/pe_package.h"
#include "mz/test/files.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::platform::close_file;
using mz::platform::file;
using mz::platform::file_error;
using mz::platform::open_file;
using mz::platform::read_file_at;
using mz::platform::detail::find_pe_package;

using bytes = std::vector<std::byte>;

// Las posiciones salen de la especificación de PE y no de pe_package.cpp: si las dos copias
// vinieran del mismo lado, un error en una no se vería.
constexpr std::size_t pe_start_field = 0x3C;
constexpr std::size_t pe_start = 0x80;
constexpr std::size_t section_count_field = pe_start + 6;
constexpr std::size_t optional_size_field = pe_start + 20;
constexpr std::size_t optional_size = 240;
constexpr std::size_t table_start = pe_start + 24 + optional_size;
constexpr std::size_t section_size = 40;
constexpr std::size_t virtual_size_field = 8;
constexpr std::size_t raw_size_field = 16;
constexpr std::size_t raw_start_field = 20;
// lld alinea cada sección en el archivo a 512 bytes, y rellena lo que sobra con ceros.
constexpr std::size_t file_alignment = 512;

void put(bytes &out, std::size_t at, std::uint32_t value, std::size_t size = 4) {
    for (std::size_t i = 0; i < size; ++i) {
        out[at + i] = static_cast<std::byte>(value >> (8 * i));
    }
}

void put(bytes &out, std::size_t at, std::string_view text) {
    std::ranges::copy(std::as_bytes(std::span{text}),
                      out.begin() + static_cast<std::ptrdiff_t>(at));
}

struct test_section {
    std::string_view m_name;
    std::string_view m_content;
};

// Un PE con lo único que mira la búsqueda: dónde empieza la cabecera, la tabla de secciones y el
// contenido de cada una.
bytes pe_image(const std::vector<test_section> &sections) {
    const std::size_t headers = 2 * file_alignment;
    bytes out(headers + (sections.size() * file_alignment));
    put(out, 0, "MZ");
    put(out, pe_start_field, pe_start);
    put(out, pe_start, "PE");
    put(out, section_count_field, static_cast<std::uint32_t>(sections.size()), 2);
    put(out, optional_size_field, optional_size, 2);
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const std::size_t entry = table_start + (i * section_size);
        const std::size_t start = headers + (i * file_alignment);
        put(out, entry, sections[i].m_name);
        put(out, entry + virtual_size_field,
            static_cast<std::uint32_t>(sections[i].m_content.size()));
        put(out, entry + raw_size_field, file_alignment);
        put(out, entry + raw_start_field, static_cast<std::uint32_t>(start));
        put(out, start, sections[i].m_content);
    }
    return out;
}

// La sección del paquete, en el medio de otras dos.
bytes with_package() {
    return pe_image({{.m_name = ".text", .m_content = "codigo"},
                     {.m_name = ".mzpak", .m_content = "el paquete"},
                     {.m_name = ".data", .m_content = "datos"}});
}
constexpr std::size_t package_entry = table_start + section_size;

// Cada test usa un nombre propio: CTest los corre en paralelo.
file opened(std::string_view name, std::span<const std::byte> content) {
    const std::string path = std::string{MZ_PLATFORM_OUTPUT} + "/" + std::string{name};
    EXPECT_TRUE(mz::test::write_file(path, content));
    return open_file(path.c_str());
}

void expect_error(std::string_view name, std::span<const std::byte> content, file_error expected) {
    const file executable = opened(name, content);
    ASSERT_EQ(executable.m_error, file_error::none);
    EXPECT_EQ(find_pe_package(executable).m_error, expected);
    close_file(executable);
}

void expect_package(std::string_view name, std::span<const std::byte> content,
                    std::string_view expected) {
    const file executable = opened(name, content);
    ASSERT_EQ(executable.m_error, file_error::none);
    const file package = find_pe_package(executable);
    ASSERT_EQ(package.m_error, file_error::none);
    bytes read(package.m_size);
    EXPECT_EQ(read_file_at(package, 0, read), file_error::none);
    EXPECT_EQ(std::string_view(reinterpret_cast<const char *>(read.data()), read.size()), expected);
    close_file(executable);
}

// El tramo mide lo que el paquete, sin el relleno hasta los 512 bytes.
TEST(PePackageTest, FindsTheSectionByItsName) {
    expect_package("good.exe", with_package(), "el paquete");
}

// La tabla se recorre entera, con la primera y la última.
TEST(PePackageTest, FindsItFirstAndLast) {
    const test_section package{.m_name = ".mzpak", .m_content = "el paquete"};
    const test_section other{.m_name = ".text", .m_content = "codigo"};
    expect_package("first.exe", pe_image({package, other}), "el paquete");
    expect_package("last.exe", pe_image({other, package}), "el paquete");
}

// Si el paquete mide justo un múltiplo de 512 bytes, no hay relleno.
TEST(PePackageTest, ASectionWithoutPaddingIsWhole) {
    const std::string full(file_alignment, 'p');
    expect_package("full.exe", pe_image({{.m_name = ".mzpak", .m_content = full}}), full);
}

// Uno más largo que empieza igual, que ocupa los 8 bytes sin un '\0' al final, y uno más corto.
TEST(PePackageTest, SimilarNamesAreNotThePackage) {
    expect_error("similar_names.exe",
                 pe_image({{.m_name = ".mzpak23", .m_content = "a"},
                           {.m_name = ".mzpak2", .m_content = "b"},
                           {.m_name = ".mzpa", .m_content = "c"}}),
                 file_error::package_not_found);
}

TEST(PePackageTest, ExecutableWithoutSectionsHasNoPackage) {
    expect_error("no_sections.exe", pe_image({}), file_error::package_not_found);
}

TEST(PePackageTest, TextFileIsNotAnExecutable) {
    expect_error("text.exe", bytes(64, std::byte{'a'}), file_error::not_an_executable);
}

// Los programas de MS-DOS también empiezan con MZ.
TEST(PePackageTest, DosProgramIsNotAnExecutable) {
    bytes image = with_package();
    put(image, pe_start, "NE");
    expect_error("dos.exe", image, file_error::not_an_executable);
}

TEST(PePackageTest, FileShorterThanTheFirstHeaderIsAnError) {
    expect_error("short.exe", bytes(10), file_error::end_of_file);
}

TEST(PePackageTest, HeaderPastTheEndIsAnError) {
    bytes image = with_package();
    put(image, pe_start_field, ~std::uint32_t{0});
    expect_error("header_outside.exe", image, file_error::end_of_file);
}

// Dice tener más secciones de las que caben en el archivo, y ninguna de las leídas es el paquete.
TEST(PePackageTest, MoreSectionsThanTheFileHasIsAnError) {
    bytes image = pe_image({{.m_name = ".text", .m_content = "codigo"}});
    put(image, section_count_field, 0xFFFF, 2);
    expect_error("extra_sections.exe", image, file_error::end_of_file);
}

TEST(PePackageTest, SectionThatStartsPastTheEndIsAnError) {
    bytes image = with_package();
    put(image, package_entry + raw_start_field, ~std::uint32_t{0});
    expect_error("package_outside.exe", image, file_error::end_of_file);
}

TEST(PePackageTest, SectionLongerThanTheFileIsAnError) {
    bytes image = with_package();
    put(image, package_entry + virtual_size_field, ~std::uint32_t{0});
    put(image, package_entry + raw_size_field, ~std::uint32_t{0});
    expect_error("package_too_long.exe", image, file_error::end_of_file);
}

// En memoria, Windows completa con ceros lo que la sección no trae en el archivo. Leída del
// archivo, lo que sigue es de otra sección.
TEST(PePackageTest, SectionLongerInMemoryThanInTheFileIsAnError) {
    bytes image = with_package();
    put(image, package_entry + virtual_size_field, file_alignment + 1);
    expect_error("package_cut.exe", image, file_error::end_of_file);
}

// Con bytes cambiados al azar, o da un error, o el tramo cae entero dentro del archivo.
TEST(PePackageProperty, BrokenExecutablesNeverGiveARangeOutsideTheFile) {
    mz::test::property_rng rng;
    const bytes good = with_package();
    // Solo las cabeceras: el contenido de las secciones no lo mira nadie.
    const std::size_t headers = table_start + (3 * section_size);
    int found = 0;
    for (int i = 0; i < 2000; ++i) {
        bytes broken = good;
        const std::uint32_t changes = 1 + (rng.next_u32() % 4);
        for (std::uint32_t change = 0; change < changes; ++change) {
            broken[rng.next_u32() % headers] = static_cast<std::byte>(rng.next_u32());
        }
        const file executable = opened("random.exe", broken);
        ASSERT_EQ(executable.m_error, file_error::none);
        const file package = find_pe_package(executable);
        if (package.m_error == file_error::none) {
            EXPECT_LE(package.m_start, broken.size());
            EXPECT_LE(package.m_size, broken.size() - package.m_start);
            ++found;
        }
        close_file(executable);
    }
    // Las dos salidas tienen que aparecer, o no se probó nada.
    EXPECT_GT(found, 0);
    EXPECT_LT(found, 2000);
}

} // namespace
