// El paquete del ejecutable de estos tests, que lleva fixtures/embedded.txt en su sección. Vale en
// los dos sistemas. La búsqueda en cada formato, con ejecutables armados a mano, está en
// elf_package_linux_test.cpp y en pe_package_test.cpp.

#include "mz/platform/embedded_package.h"
#include "mz/platform/file.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

namespace {

using mz::platform::close_file;
using mz::platform::file;
using mz::platform::file_error;
using mz::platform::open_embedded_package;
using mz::platform::open_own_package;
using mz::platform::read_file_at;

using bytes = std::vector<std::byte>;

TEST(OwnPackageTest, ReadsWhatTheBuildPutIn) {
    const bytes expected = mz::test::read_file(MZ_EMBEDDED_FILE);
    ASSERT_FALSE(expected.empty());
    const file source = open_own_package();
    ASSERT_EQ(source.m_error, file_error::none);
    bytes read(source.m_size);
    EXPECT_EQ(read_file_at(source, 0, read), file_error::none);
    EXPECT_EQ(read, expected);
    close_file(source);
}

// Después de la sección el archivo sigue. Sin el límite, este byte se leería sin error.
TEST(OwnPackageTest, DoesNotReadPastTheSection) {
    const file source = open_own_package();
    ASSERT_EQ(source.m_error, file_error::none);
    bytes out(1);
    EXPECT_EQ(read_file_at(source, source.m_size - 1, out), file_error::none);
    EXPECT_EQ(read_file_at(source, source.m_size, out), file_error::end_of_file);

    // El mismo archivo, con un tramo de un byte más: ese byte existe.
    const file longer{
        .m_handle = source.m_handle, .m_start = source.m_start, .m_size = source.m_size + 1};
    EXPECT_EQ(read_file_at(longer, source.m_size, out), file_error::none);
    close_file(source);
}

// Además del error, que no quede nada abierto.
void expect_error(const std::string &path, file_error expected) {
    const std::ptrdiff_t before = mz::test::open_descriptors();
    EXPECT_EQ(open_embedded_package(path.c_str()).m_error, expected);
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

TEST(EmbeddedPackageTest, MissingFileIsNotFound) {
    expect_error(MZ_PLATFORM_OUTPUT "/missing.exe", file_error::not_found);
}

TEST(EmbeddedPackageTest, FileThatIsNotAnExecutableIsClosed) {
    const std::string path = MZ_PLATFORM_OUTPUT "/not_an_executable.txt";
    ASSERT_TRUE(mz::test::write_file(path, bytes(256, std::byte{'a'})));
    expect_error(path, file_error::not_an_executable);
}

} // namespace
