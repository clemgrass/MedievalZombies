// Lo que solo Windows hace al abrir un archivo. No se compila para Linux: ahí una ruta son bytes
// cualquiera, que nadie convierte, y NUL es un nombre de archivo como los demás.

#include "mz/platform/file.h"

#include <gtest/gtest.h>

namespace {

using mz::platform::file_error;
using mz::platform::open_file;

// NUL, el /dev/null de Windows, existe en todas las carpetas y se deja abrir.
TEST(OpenFileWindowsTest, DeviceIsNotAFile) {
    EXPECT_EQ(open_file("NUL").m_error, file_error::not_a_file);
}

// 0xFF no aparece nunca en UTF-8. Sin revisarlo, Windows lo cambiaría por otro carácter y abriría,
// o no encontraría, un archivo que nadie pidió.
TEST(OpenFileWindowsTest, PathThatIsNotUtf8IsAnOpenError) {
    EXPECT_EQ(open_file(MZ_PLATFORM_OUTPUT "/\xFF.bin").m_error, file_error::open_failed);
}

} // namespace
