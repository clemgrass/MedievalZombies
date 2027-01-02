#include "mz/platform/file.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace {

using mz::platform::close_file;
using mz::platform::file;
using mz::platform::file_error;
using mz::platform::open_file;
using mz::platform::read_file_at;

constexpr std::array content{std::byte{10}, std::byte{11}, std::byte{12}, std::byte{13},
                             std::byte{14}};

// Un archivo con `content`. Cada test usa un nombre propio: CTest los corre en paralelo.
std::string written(std::string_view name) {
    std::string path = std::string{MZ_PLATFORM_OUTPUT} + "/" + std::string{name};
    EXPECT_TRUE(mz::test::write_file(path, content));
    return path;
}

TEST(OpenFileTest, KnowsTheSizeOfTheFile) {
    const file source = open_file(written("size.bin").c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    EXPECT_EQ(source.m_size, content.size());
    close_file(source);
}

TEST(OpenFileTest, MissingFileIsNotFound) {
    EXPECT_EQ(open_file(MZ_PLATFORM_OUTPUT "/missing.bin").m_error, file_error::not_found);
    // Windows tiene otro error para cuando lo que falta es la carpeta.
    EXPECT_EQ(open_file(MZ_PLATFORM_OUTPUT "/missing/file.bin").m_error, file_error::not_found);
}

// El engine escribe las rutas en UTF-8. El archivo toma su nombre por otro camino, el de la
// biblioteca estándar: con el mismo, un error al convertir la ruta se cancelaría solo.
TEST(OpenFileTest, PathIsUtf8) {
    std::error_code error;
    std::filesystem::rename(written("before_rename.bin"),
                            std::filesystem::path{MZ_PLATFORM_OUTPUT} / u8"canción.bin", error);
    ASSERT_FALSE(error) << error.message();

    const file source = open_file(MZ_PLATFORM_OUTPUT "/canción.bin");
    ASSERT_EQ(source.m_error, file_error::none);
    EXPECT_EQ(source.m_size, content.size());
    close_file(source);
}

// open(2) abre una carpeta sin quejarse; fallaría recién al leer.
TEST(OpenFileTest, FolderIsNotAFile) {
    EXPECT_EQ(open_file(MZ_PLATFORM_OUTPUT).m_error, file_error::not_a_file);
}

// Linux no acepta rutas de más de 4096 bytes. Un archivo sin permiso daría el mismo error, pero
// en el contenedor de la CI los tests corren como root, que los puede abrir todos.
TEST(OpenFileTest, PathTheSystemRejectsIsAnOpenError) {
    const std::string path(5000, 'a');
    EXPECT_EQ(open_file(path.c_str()).m_error, file_error::open_failed);
}

TEST(ReadFileAtTest, ReadsTheWholeFile) {
    const file source = open_file(written("whole.bin").c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    std::array<std::byte, content.size()> out{};
    EXPECT_EQ(read_file_at(source, 0, out), file_error::none);
    EXPECT_EQ(out, content);
    close_file(source);
}

// Leer un tramo dos veces da lo mismo: no hay un cursor que avance.
TEST(ReadFileAtTest, ReadsTheSameRangeTwice) {
    const file source = open_file(written("range.bin").c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    for (int i = 0; i < 2; ++i) {
        std::array<std::byte, 2> out{};
        EXPECT_EQ(read_file_at(source, 3, out), file_error::none);
        EXPECT_EQ(out, (std::array{content[3], content[4]}));
    }
    close_file(source);
}

TEST(ReadFileAtTest, RangePastTheEndIsEndOfFile) {
    const file source = open_file(written("past_the_end.bin").c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    std::array<std::byte, 2> out{};
    EXPECT_EQ(read_file_at(source, 4, out), file_error::end_of_file);
    // Con este offset, sumarle el largo da la vuelta a los 64 bits y parecería caber.
    EXPECT_EQ(read_file_at(source, ~std::uint64_t{0}, out), file_error::end_of_file);
    close_file(source);
}

// El archivo se acorta después de abrirlo: el tamaño que se vio ya no vale.
TEST(ReadFileAtTest, FileCutAfterOpeningIsEndOfFile) {
    const std::string path = written("cut.bin");
    const file source = open_file(path.c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    std::filesystem::resize_file(path, 4);
    std::array<std::byte, 2> out{};
    EXPECT_EQ(read_file_at(source, 3, out), file_error::end_of_file);
    close_file(source);
}

// Un tramo de un archivo: los offsets se cuentan desde su inicio, y termina donde dice, aunque
// el archivo siga.
TEST(ReadFileAtTest, PartOfAFileHasItsOwnStartAndEnd) {
    const file whole = open_file(written("part.bin").c_str());
    ASSERT_EQ(whole.m_error, file_error::none);
    const file part{.m_handle = whole.m_handle, .m_start = 1, .m_size = 3};
    std::array<std::byte, 2> out{};
    EXPECT_EQ(read_file_at(part, 1, out), file_error::none);
    EXPECT_EQ(out, (std::array{content[2], content[3]}));
    EXPECT_EQ(read_file_at(part, 2, out), file_error::end_of_file);
    close_file(whole);
}

// El sistema no puede leer de un descriptor que no existe.
TEST(ReadFileAtTest, ReadTheSystemRejectsIsAReadError) {
    std::array<std::byte, 1> out{};
    EXPECT_EQ(read_file_at(file{.m_size = 1}, 0, out), file_error::read_failed);
}

// Ni el camino bueno ni los de error dejan un descriptor abierto. La carpeta es el caso que se
// olvida: se abre antes de saber que no es un archivo.
TEST(FileTest, LeavesNoOpenDescriptors) {
    const std::string path = written("descriptors.bin");
    const std::ptrdiff_t before = mz::test::open_descriptors();

    const file source = open_file(path.c_str());
    ASSERT_EQ(source.m_error, file_error::none);
    EXPECT_EQ(mz::test::open_descriptors(), before + 1);
    close_file(source);
    static_cast<void>(open_file(MZ_PLATFORM_OUTPUT));
    static_cast<void>(open_file(MZ_PLATFORM_OUTPUT "/missing.bin"));

    EXPECT_EQ(mz::test::open_descriptors(), before);
}

TEST(CloseFileDeathTest, FileThatIsNotOpenAborts) {
    // Entre los dos va la función del sistema que falló: close o CloseHandle.
    EXPECT_DEATH(close_file(file{}), "platform::close_file: .*falló");
}

// Un descriptor que existió no es lo mismo que el -1 de arriba: aquí el que se queja es el sistema.
TEST(CloseFileDeathTest, ClosingTwiceAborts) {
    const std::string path = written("closed_twice.bin");
    EXPECT_DEATH(
        {
            const file source = open_file(path.c_str());
            close_file(source);
            close_file(source);
        },
        "platform::close_file: .*falló");
}

} // namespace
