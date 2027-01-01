// El archivo que termina antes que el tamaño que vio open_file, por los dos caminos del cargador.
// No se compila para Windows: usa un archivo de sysfs, que dice medir 4096 bytes y al leerlo
// entrega unos pocos. Con uno común habría que cortarlo justo entre la apertura y la lectura.

#include "mz/core/arena.h"
#include "mz/core/region.h"
#include "mz/platform/file.h"
#include "mz/resources/loader.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <utility>

namespace {

using mz::core::arena;
using mz::platform::file_error;
using mz::resources::load_error;
using mz::resources::loader;

arena make_arena() {
    auto block = mz::core::region::create("arena del test", std::size_t{1} << 20U);
    return arena{std::move(block).value()};
}

// Además del error, que no quede nada abierto ni ocupado en la arena.
TEST(ShortFileTest, LooseFileThatEndsEarlyIsAnError) {
    arena memory = make_arena();
    const std::ptrdiff_t before = mz::test::open_descriptors();
    const auto asset = loader{"/sys/devices/system/cpu"}.load("online", memory);
    ASSERT_FALSE(asset.has_value());
    EXPECT_EQ(asset.error(), load_error{file_error::end_of_file});
    EXPECT_EQ(memory.used(), 0U);
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

TEST(ShortFileTest, PackageThatEndsEarlyIsAnError) {
    arena memory = make_arena();
    const std::ptrdiff_t before = mz::test::open_descriptors();
    const auto source =
        loader::open_package(mz::platform::open_file("/sys/devices/system/cpu/online"), memory);
    ASSERT_FALSE(source.has_value());
    EXPECT_EQ(source.error(), load_error{file_error::end_of_file});
    EXPECT_EQ(memory.used(), 0U);
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

} // namespace
