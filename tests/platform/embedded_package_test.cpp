#include "mz/platform/embedded_package.h"
#include "mz/platform/file.h"
#include "mz/test/files.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <elf.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::platform::close_file;
using mz::platform::file;
using mz::platform::file_error;
using mz::platform::open_embedded_package;
using mz::platform::open_own_package;
using mz::platform::read_file_at;

using bytes = std::vector<std::byte>;

// Todo lo que hay en el tramo, o nada si no se pudo leer.
bytes read_all(const file &source) {
    bytes out(source.m_size);
    return read_file_at(source, 0, out) == file_error::none ? out : bytes{};
}

// --- El ejecutable de estos tests, que lleva fixtures/embedded.txt en su sección ---

TEST(OwnPackageTest, ReadsWhatTheBuildPutIn) {
    const bytes expected = mz::test::read_file(MZ_EMBEDDED_FILE);
    ASSERT_FALSE(expected.empty());
    const file source = open_own_package();
    ASSERT_EQ(source.m_error, file_error::none);
    EXPECT_EQ(read_all(source), expected);
    close_file(source);
}

// Después de la sección el archivo sigue. Sin el límite, este byte se leería sin error.
TEST(OwnPackageTest, DoesNotReadPastTheSection) {
    const file source = open_own_package();
    ASSERT_EQ(source.m_error, file_error::none);
    ASSERT_GT(std::filesystem::file_size("/proc/self/exe"), source.m_start + source.m_size);
    bytes out(1);
    EXPECT_EQ(read_file_at(source, source.m_size - 1, out), file_error::none);
    EXPECT_EQ(read_file_at(source, source.m_size, out), file_error::end_of_file);
    close_file(source);
}

// --- ELFs armados a mano ---

struct test_section {
    std::string_view m_name;
    std::string_view m_content;
};

// Un ELF con lo único que mira la búsqueda: la cabecera, el contenido de las secciones, sus
// nombres y, al final, la tabla de secciones. Como en uno de verdad, la primera sección está
// vacía y la última es la de los nombres.
struct elf_image {
    Elf64_Ehdr m_header{};
    std::vector<Elf64_Shdr> m_sections;
    std::string m_content;

    explicit elf_image(const std::vector<test_section> &sections) {
        std::memcpy(m_header.e_ident, ELFMAG, SELFMAG);
        m_header.e_ident[EI_CLASS] = ELFCLASS64;
        std::string names(1, '\0');
        m_sections.emplace_back();
        for (const test_section &section : sections) {
            add(names.size(), section.m_content);
            names += section.m_name;
            names += '\0';
        }
        const std::size_t own_name = names.size();
        names += ".shstrtab";
        names += '\0';
        add(own_name, names);
        m_header.e_shoff = sizeof(Elf64_Ehdr) + m_content.size();
        m_header.e_shnum = static_cast<Elf64_Half>(m_sections.size());
        m_header.e_shstrndx = static_cast<Elf64_Half>(m_sections.size() - 1);
    }

    void add(std::size_t name, std::string_view content) {
        Elf64_Shdr section{};
        section.sh_name = static_cast<Elf64_Word>(name);
        section.sh_offset = sizeof(Elf64_Ehdr) + m_content.size();
        section.sh_size = content.size();
        m_sections.push_back(section);
        m_content += content;
    }

    [[nodiscard]] bytes file_bytes() const {
        bytes out;
        const auto append = [&out](std::span<const std::byte> part) {
            out.insert(out.end(), part.begin(), part.end());
        };
        append(std::as_bytes(std::span{&m_header, 1}));
        append(std::as_bytes(std::span{m_content}));
        append(std::as_bytes(std::span{m_sections}));
        return out;
    }
};

// La sección del paquete, en el medio de otras dos.
elf_image with_package() {
    return elf_image{{{.m_name = ".text", .m_content = "codigo"},
                      {.m_name = ".mzpak", .m_content = "el paquete"},
                      {.m_name = ".data", .m_content = "datos"}}};
}
constexpr std::size_t package_index = 2;

// Cada test usa un nombre propio: CTest los corre en paralelo.
std::string written(std::string_view name, std::span<const std::byte> content) {
    std::string path = std::string{MZ_PLATFORM_OUTPUT} + "/" + std::string{name};
    EXPECT_TRUE(mz::test::write_file(path, content));
    return path;
}

// Además del error, que no quede nada abierto.
void expect_error(const std::string &path, file_error expected) {
    const std::ptrdiff_t before = mz::test::open_descriptors();
    EXPECT_EQ(open_embedded_package(path.c_str()).m_error, expected);
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

TEST(EmbeddedPackageTest, FindsTheSectionByItsName) {
    const file source =
        open_embedded_package(written("good.elf", with_package().file_bytes()).c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    EXPECT_EQ(source.m_size, 10U);
    const bytes read = read_all(source);
    EXPECT_EQ(std::string_view(reinterpret_cast<const char *>(read.data()), read.size()),
              "el paquete");
    close_file(source);
}

// Uno más largo que empieza igual, y uno más corto.
TEST(EmbeddedPackageTest, SimilarNamesAreNotThePackage) {
    const elf_image image{
        {{.m_name = ".mzpak2", .m_content = "a"}, {.m_name = ".mzpa", .m_content = "b"}}};
    expect_error(written("similar_names.elf", image.file_bytes()), file_error::package_not_found);
}

// Lo que dejaría una herramienta que borra la tabla de secciones.
TEST(EmbeddedPackageTest, ExecutableWithoutSectionsHasNoPackage) {
    elf_image image = with_package();
    image.m_header.e_shoff = 0;
    image.m_header.e_shnum = 0;
    image.m_header.e_shstrndx = 0;
    expect_error(written("no_sections.elf", image.file_bytes()), file_error::package_not_found);
}

TEST(EmbeddedPackageTest, MissingFileIsNotFound) {
    expect_error(MZ_PLATFORM_OUTPUT "/missing.elf", file_error::not_found);
}

TEST(EmbeddedPackageTest, FileThatIsNotAnElfIsNotAnExecutable) {
    expect_error(written("text.elf", bytes(sizeof(Elf64_Ehdr), std::byte{'a'})),
                 file_error::not_an_executable);
}

// Sus cabeceras tienen otro tamaño: leerlas como las de 64 bits daría basura.
TEST(EmbeddedPackageTest, Elf32IsNotAnExecutable) {
    elf_image image = with_package();
    image.m_header.e_ident[EI_CLASS] = ELFCLASS32;
    expect_error(written("elf32.elf", image.file_bytes()), file_error::not_an_executable);
}

TEST(EmbeddedPackageTest, FileShorterThanTheHeaderIsAnError) {
    expect_error(written("short.elf", bytes(10)), file_error::end_of_file);
}

TEST(EmbeddedPackageTest, SectionTablePastTheEndIsAnError) {
    elf_image image = with_package();
    image.m_header.e_shoff = std::uint64_t{1} << 40U;
    expect_error(written("table_outside.elf", image.file_bytes()), file_error::end_of_file);
}

// La tabla empieza bien y el archivo se corta antes de la última sección, que es la de los
// nombres.
TEST(EmbeddedPackageTest, TruncatedSectionTableIsAnError) {
    bytes content = with_package().file_bytes();
    content.pop_back();
    expect_error(written("table_cut.elf", content), file_error::end_of_file);
}

// Dice tener una sección más de las que hay, y ninguna de las que hay es la del paquete.
TEST(EmbeddedPackageTest, MoreSectionsThanTheFileHasIsAnError) {
    elf_image image{{{.m_name = ".text", .m_content = "codigo"}}};
    ++image.m_header.e_shnum;
    expect_error(written("extra_section.elf", image.file_bytes()), file_error::end_of_file);
}

TEST(EmbeddedPackageTest, NamesPastTheEndAreAnError) {
    elf_image image = with_package();
    image.m_sections.back().sh_offset = std::uint64_t{1} << 40U;
    expect_error(written("names_outside.elf", image.file_bytes()), file_error::end_of_file);
}

TEST(EmbeddedPackageTest, NameOutsideItsTableIsSkipped) {
    elf_image image = with_package();
    image.m_sections[package_index].sh_name = 1U << 30U;
    expect_error(written("name_outside.elf", image.file_bytes()), file_error::package_not_found);
}

TEST(EmbeddedPackageTest, SectionThatStartsPastTheEndIsAnError) {
    elf_image image = with_package();
    image.m_sections[package_index].sh_offset = std::uint64_t{1} << 40U;
    expect_error(written("package_outside.elf", image.file_bytes()), file_error::end_of_file);
}

// Con este tamaño, sumarle el inicio da la vuelta a los 64 bits y parecería caber.
TEST(EmbeddedPackageTest, SectionLongerThanTheFileIsAnError) {
    elf_image image = with_package();
    image.m_sections[package_index].sh_size = ~std::uint64_t{0};
    expect_error(written("package_too_long.elf", image.file_bytes()), file_error::end_of_file);
}

// Con bytes cambiados al azar, o da un error, o el tramo cae entero dentro del archivo.
TEST(EmbeddedPackageProperty, BrokenExecutablesNeverGiveARangeOutsideTheFile) {
    mz::test::property_rng rng;
    const bytes good = with_package().file_bytes();
    int opened = 0;
    for (int i = 0; i < 2000; ++i) {
        bytes broken = good;
        const std::uint32_t changes = 1 + (rng.next_u32() % 4);
        for (std::uint32_t change = 0; change < changes; ++change) {
            broken[rng.next_u32() % broken.size()] = static_cast<std::byte>(rng.next_u32());
        }
        const file source = open_embedded_package(written("random.elf", broken).c_str());
        if (source.m_error != file_error::none) {
            continue;
        }
        ASSERT_LE(source.m_start, broken.size());
        ASSERT_LE(source.m_size, broken.size() - source.m_start);
        EXPECT_EQ(read_all(source).size(), source.m_size);
        close_file(source);
        ++opened;
    }
    // Las dos salidas tienen que aparecer, o no se probó nada.
    EXPECT_GT(opened, 0);
    EXPECT_LT(opened, 2000);
}

} // namespace
