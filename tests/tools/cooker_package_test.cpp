#include "mz/cooker/error.h"
#include "mz/cooker/package.h"
#include "mz/core/package_format.h"
#include "mz/test/files.h"
#include "test_files.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::cooker::cook_error_kind;
using mz::cooker::pack_files;
using mz::test::output_path;
using mz::test::read_file;
using mz::test::write_file;

using bytes = std::vector<std::byte>;

const bytes content_a(100, std::byte{1});
// Más que el búfer de una lectura de stdio.
const bytes content_b(10'000, std::byte{2});

// Una carpeta con a.mzasset, models/b.mzasset y empty.mzasset. Cada test usa un nombre propio:
// CTest los corre en paralelo.
std::string folder_with_resources(std::string_view name) {
    std::string folder = output_path(name);
    std::filesystem::create_directories(folder + "/models");
    EXPECT_TRUE(write_file(folder + "/a.mzasset", content_a));
    EXPECT_TRUE(write_file(folder + "/models/b.mzasset", content_b));
    EXPECT_TRUE(write_file(folder + "/empty.mzasset", {}));
    return folder;
}

// Cada recurso queda con la ruta que se pidió como nombre, en el orden pedido y byte a byte.
TEST(PackFilesTest, PutsEachFileUnderItsName) {
    const std::string folder = folder_with_resources("pack_names");
    const std::string package = folder + "/out.mzpak";
    const std::array<std::string_view, 3> names{"models/b.mzasset", "empty.mzasset", "a.mzasset"};
    ASSERT_TRUE(pack_files(package, folder, names).has_value());

    const bytes packed = read_file(package);
    const auto table = mz::core::read_package(packed, packed.size());
    ASSERT_TRUE(table.has_value());
    ASSERT_EQ(table.value().entry_count(), names.size());
    const std::array expected{content_b, bytes{}, content_a};
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto entry = table.value().entry(i);
        EXPECT_EQ(entry.name(), names.at(i));
        const auto resource = std::span{packed}.subspan(entry.m_offset, entry.m_size);
        EXPECT_EQ(bytes(resource.begin(), resource.end()), expected.at(i));
    }
}

// La release tiene que ser reproducible, y el paquete va adentro del ejecutable.
TEST(PackFilesTest, PackingTwiceGivesTheSameBytes) {
    const std::string folder = folder_with_resources("pack_twice");
    const std::array<std::string_view, 3> names{"models/b.mzasset", "empty.mzasset", "a.mzasset"};
    ASSERT_TRUE(pack_files(folder + "/first.mzpak", folder, names).has_value());
    ASSERT_TRUE(pack_files(folder + "/second.mzpak", folder, names).has_value());

    const bytes first = read_file(folder + "/first.mzpak");
    EXPECT_FALSE(first.empty());
    EXPECT_EQ(first, read_file(folder + "/second.mzpak"));
}

// El paquete anterior no se toca: escribirlo es lo último.
TEST(PackFilesTest, AMissingResourceIsAnErrorThatNamesIt) {
    const std::string folder = folder_with_resources("pack_missing");
    const std::string package = folder + "/out.mzpak";
    ASSERT_TRUE(write_file(package, content_a));
    const std::array<std::string_view, 2> names{"a.mzasset", "models/c.mzasset"};

    const auto packed = pack_files(package, folder, names);
    ASSERT_FALSE(packed.has_value());
    EXPECT_EQ(packed.error().m_kind, cook_error_kind::cannot_read_resource);
    EXPECT_EQ(packed.error().m_object, folder + "/models/c.mzasset");
    EXPECT_EQ(read_file(package), content_a);
}

// fopen abre una carpeta sin quejarse, y falla recién al leer.
TEST(PackFilesTest, AResourceThatCannotBeReadIsAnError) {
    const std::string folder = folder_with_resources("pack_unreadable");
    const std::array<std::string_view, 1> names{"models"};

    const auto packed = pack_files(folder + "/out.mzpak", folder, names);
    ASSERT_FALSE(packed.has_value());
    EXPECT_EQ(packed.error().m_kind, cook_error_kind::cannot_read_resource);
}

TEST(PackFilesTest, APackageThatCannotBeWrittenIsAnError) {
    const std::string folder = folder_with_resources("pack_unwritable");
    const std::array<std::string_view, 1> names{"a.mzasset"};

    const auto packed = pack_files(folder + "/no_existe/out.mzpak", folder, names);
    ASSERT_FALSE(packed.has_value());
    EXPECT_EQ(packed.error().m_kind, cook_error_kind::cannot_write);
}

} // namespace
