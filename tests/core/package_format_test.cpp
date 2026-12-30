#include "mz/core/package_format.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::core::is_resource_name;
using mz::core::package_entry;
using mz::core::package_error;
using mz::core::package_format_version;
using mz::core::package_header;
using mz::core::package_input;
using mz::core::package_max_entries;
using mz::core::package_max_table_size;
using mz::core::package_size;
using mz::core::package_view;
using mz::core::read_package;
using mz::core::resource_name_size;
using mz::core::write_package;

using bytes = std::vector<std::byte>;

bytes text(std::string_view s) {
    bytes out(s.size());
    std::ranges::transform(s, out.begin(), [](char c) { return static_cast<std::byte>(c); });
    return out;
}

bytes write(std::span<const package_input> inputs) {
    bytes out(package_size(inputs));
    write_package(out, inputs);
    return out;
}

// Lo que se lee al abrir el paquete.
std::span<const std::byte> head_of(const bytes &file) {
    return std::span{file}.first(std::min(file.size(), package_max_table_size));
}

auto read(const bytes &file) { return read_package(head_of(file), file.size()); }

// Dónde empieza la entrada `index` de la tabla.
constexpr std::size_t entry_at(std::size_t index) {
    return sizeof(package_header) + (index * sizeof(package_entry));
}

// Pisa un campo del archivo, para armar paquetes rotos a partir de uno bueno.
template <typename T> void patch(bytes &file, std::size_t offset, T value) {
    ASSERT_LE(offset + sizeof(T), file.size());
    std::memcpy(file.data() + offset, &value, sizeof(T));
}

template <typename T> T field(const bytes &file, std::size_t offset) {
    T value{};
    std::memcpy(&value, file.data() + offset, sizeof(T));
    return value;
}

// El paquete de los tests de archivos rotos:
//
//   0    cabecera              24 B
//   24   entrada 0 "a.bin"     64 B
//   88   entrada 1 "dir/b.bin" 64 B
//   152  recurso 0 "hello"      5 B
//   157  recurso 1             20 B
//   177  fin
constexpr std::size_t first_resource = 152;
constexpr std::size_t second_resource = 157;
constexpr std::size_t two_entry_size = 177;

bytes two_entry_package() {
    const bytes hello = text("hello");
    const bytes twenty = text("veinte bytes exactos");
    return write(std::array{package_input{.m_name = "a.bin", .m_bytes = hello},
                            package_input{.m_name = "dir/b.bin", .m_bytes = twenty}});
}

void expect_error(const bytes &file, package_error expected) {
    const auto package = read(file);
    ASSERT_FALSE(package.has_value());
    EXPECT_EQ(package.error(), expected);
}

// --- Los nombres ---

TEST(ResourceNameTest, FillsTheFieldUpToItsTerminator) {
    EXPECT_TRUE(is_resource_name("models/room.mzasset"));
    EXPECT_TRUE(is_resource_name(std::string(resource_name_size - 1, 'a')));
    EXPECT_FALSE(is_resource_name(std::string(resource_name_size, 'a')));
}

TEST(ResourceNameTest, EmptyOrWithATerminatorInsideIsNotAName) {
    EXPECT_FALSE(is_resource_name(""));
    EXPECT_FALSE(is_resource_name(std::string_view{"a\0b", 3}));
}

// --- El escritor y el lector ---

// Los offsets de cada campo son parte del formato.
TEST(PackageFormatTest, FieldsAreAtFixedOffsets) {
    const bytes file = two_entry_package();
    ASSERT_EQ(file.size(), two_entry_size);
    EXPECT_EQ(bytes(file.begin(), file.begin() + 4), text("MZPK"));
    EXPECT_EQ(field<std::uint32_t>(file, 4), 1U);
    EXPECT_EQ(field<std::uint64_t>(file, 8), two_entry_size);
    EXPECT_EQ(field<std::uint64_t>(file, 16), 2U);
    EXPECT_EQ(bytes(file.begin() + 88, file.begin() + 98),
              text(std::string_view{"dir/b.bin\0", 10}));
    EXPECT_EQ(field<std::uint64_t>(file, 88 + 48), second_resource);
    EXPECT_EQ(field<std::uint64_t>(file, 88 + 56), 20U);
    EXPECT_EQ(bytes(file.begin() + first_resource, file.begin() + second_resource), text("hello"));
    EXPECT_EQ(bytes(file.begin() + second_resource, file.end()), text("veinte bytes exactos"));
}

TEST(PackageFormatTest, ReadsBackWhatWasWritten) {
    const bytes file = two_entry_package();
    const auto package = read(file);
    ASSERT_TRUE(package.has_value());
    ASSERT_EQ(package.value().entry_count(), 2U);
    const package_entry second = package.value().entry(1);
    EXPECT_EQ(second.name(), "dir/b.bin");
    EXPECT_EQ(second.m_offset, second_resource);
    EXPECT_EQ(second.m_size, 20U);
}

TEST(PackageFormatTest, FindsAnEntryByItsWholeName) {
    const bytes file = two_entry_package();
    const auto package = read(file);
    ASSERT_TRUE(package.has_value());
    const std::optional<package_entry> found = package.value().find("a.bin");
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found.value_or(package_entry{}).m_offset, first_resource);
    EXPECT_FALSE(package.value().find("b.bin").has_value());
    EXPECT_FALSE(package.value().find("a.bi").has_value());
}

TEST(PackageFormatTest, EmptyPackageIsValid) {
    const auto package = read(write({}));
    ASSERT_TRUE(package.has_value());
    EXPECT_EQ(package.value().entry_count(), 0U);
}

// Un recurso vacío no ocupa lugar: el siguiente empieza en el mismo offset, y no se pisan.
TEST(PackageFormatTest, EmptyResourceIsValid) {
    const bytes hello = text("hello");
    const bytes file = write(std::array{package_input{.m_name = "empty", .m_bytes = {}},
                                        package_input{.m_name = "hello", .m_bytes = hello}});
    EXPECT_TRUE(read(file).has_value());
}

TEST(PackageFormatTest, FullTableIsValid) {
    const bytes hello = text("hello");
    std::vector<std::string> names(package_max_entries);
    std::vector<package_input> inputs(package_max_entries);
    for (std::size_t i = 0; i < package_max_entries; ++i) {
        names[i] = std::to_string(i);
        inputs[i] = {.m_name = names[i], .m_bytes = hello};
    }
    const bytes file = write(inputs);
    const auto package = read(file);
    ASSERT_TRUE(package.has_value());
    EXPECT_TRUE(package.value().find("255").has_value());
}

// --- Paquetes rotos: dan un error y no abortan ---

TEST(PackageFormatTest, FileSmallerThanTheHeaderIsRejected) {
    expect_error({}, package_error::too_small);
    expect_error(bytes(sizeof(package_header) - 1), package_error::too_small);
}

TEST(PackageFormatTest, OtherSignatureIsRejected) {
    bytes file = two_entry_package();
    file[3] = std::byte{'S'};
    expect_error(file, package_error::bad_signature);
}

TEST(PackageFormatTest, OtherVersionIsRejected) {
    bytes file = two_entry_package();
    patch(file, offsetof(package_header, m_format_version), package_format_version + 1);
    expect_error(file, package_error::bad_version);
}

TEST(PackageFormatTest, TruncatedOrLongerFileIsRejected) {
    bytes file = two_entry_package();
    file.pop_back();
    expect_error(file, package_error::size_mismatch);
    file.resize(two_entry_size + 1);
    expect_error(file, package_error::size_mismatch);
}

TEST(PackageFormatTest, TableThatDoesNotFitIsRejected) {
    bytes file = two_entry_package();
    patch(file, offsetof(package_header, m_entry_count), std::uint64_t{3});
    expect_error(file, package_error::table_out_of_bounds);
}

// Con esta cuenta, el tamaño de la tabla da la vuelta en 64 bits y queda en 0.
TEST(PackageFormatTest, EntryCountThatOverflowsIsRejected) {
    bytes file = two_entry_package();
    patch(file, offsetof(package_header, m_entry_count), std::uint64_t{1} << 58U);
    expect_error(file, package_error::table_out_of_bounds);
}

TEST(PackageFormatTest, MoreEntriesThanTheFormatAllowsIsRejected) {
    bytes file(entry_at(package_max_entries + 1));
    patch(file, 0, mz::core::package_signature);
    patch(file, offsetof(package_header, m_format_version), package_format_version);
    patch(file, offsetof(package_header, m_total_size), std::uint64_t{file.size()});
    patch(file, offsetof(package_header, m_entry_count), std::uint64_t{package_max_entries + 1});
    expect_error(file, package_error::table_out_of_bounds);
}

TEST(PackageFormatTest, EmptyNameIsRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(1), '\0');
    expect_error(file, package_error::bad_name);
}

TEST(PackageFormatTest, NameWithoutTerminatorIsRejected) {
    bytes file = two_entry_package();
    std::array<char, resource_name_size> name{};
    name.fill('a');
    patch(file, entry_at(0), name);
    expect_error(file, package_error::bad_name);
}

TEST(PackageFormatTest, EntryPointingOutsideIsRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(1) + offsetof(package_entry, m_offset), std::uint64_t{two_entry_size + 1});
    expect_error(file, package_error::entry_out_of_bounds);
}

TEST(PackageFormatTest, EntryEndingOneByteOutsideIsRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(1) + offsetof(package_entry, m_size), std::uint64_t{21});
    expect_error(file, package_error::entry_out_of_bounds);
}

// offset + size da la vuelta en 64 bits y queda en 0: la comparación ingenua,
// `offset + size <= total`, lo dejaría pasar.
TEST(PackageFormatTest, SizeThatOverflowsWhenAddedIsRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(1) + offsetof(package_entry, m_size),
          std::numeric_limits<std::uint64_t>::max() - second_resource + 1);
    expect_error(file, package_error::entry_out_of_bounds);
}

TEST(PackageFormatTest, OverlappingEntriesAreRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(1) + offsetof(package_entry, m_offset),
          std::uint64_t{second_resource - 1});
    expect_error(file, package_error::entries_out_of_order);
}

TEST(PackageFormatTest, EntryOverlappingTheTableIsRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(0) + offsetof(package_entry, m_offset), std::uint64_t{first_resource - 1});
    expect_error(file, package_error::entries_out_of_order);
}

// El segundo nombre es igual hasta su '\0', con basura detrás: sigue siendo el mismo nombre.
TEST(PackageFormatTest, RepeatedNameIsRejected) {
    bytes file = two_entry_package();
    patch(file, entry_at(1), std::array{'a', '.', 'b', 'i', 'n', '\0', 'x'});
    expect_error(file, package_error::repeated_name);
}

// --- Errores del programador: abortan en todos los builds ---

TEST(PackageFormatDeathTest, EntryPastTheCountAborts) {
    const bytes file = two_entry_package();
    const auto package = read(file);
    ASSERT_TRUE(package.has_value());
    EXPECT_DEATH(static_cast<void>(package.value().entry(2)), "entrada 2 de un paquete con 2");
}

// Pasar menos bytes de los que hay haría parecer truncado un paquete bueno.
TEST(PackageFormatDeathTest, HeadOfTheWrongSizeAborts) {
    const bytes file = two_entry_package();
    EXPECT_DEATH(static_cast<void>(read_package(std::span{file}.first(100), file.size())),
                 "mide 100 bytes y tiene que medir 177");
}

TEST(PackageFormatDeathTest, OutputOfTheWrongSizeAborts) {
    const std::array inputs{package_input{.m_name = "a", .m_bytes = {}}};
    bytes out(package_size(inputs) + 1);
    EXPECT_DEATH(write_package(out, inputs), "mide 89 bytes y el paquete 88");
}

TEST(PackageFormatDeathTest, MoreInputsThanTheFormatAllowsAborts) {
    const std::vector<package_input> inputs(package_max_entries + 1);
    bytes out(package_size(inputs));
    EXPECT_DEATH(write_package(out, inputs), "257 recursos \\(el máximo es 256\\)");
}

TEST(PackageFormatDeathTest, WritingAnInvalidNameAborts) {
    const std::array inputs{package_input{.m_name = "", .m_bytes = {}}};
    bytes out(package_size(inputs));
    EXPECT_DEATH(write_package(out, inputs), "\"\" no es un nombre de recurso");
}

TEST(PackageFormatDeathTest, WritingARepeatedNameAborts) {
    const std::array inputs{package_input{.m_name = "a", .m_bytes = {}},
                            package_input{.m_name = "a", .m_bytes = {}}};
    bytes out(package_size(inputs));
    EXPECT_DEATH(write_package(out, inputs), "el recurso \"a\" está dos veces");
}

// --- Propiedad: si la tabla se acepta, cada recurso cae dentro del paquete ---

// Un paquete válido con algunos bytes de la cabecera o de la tabla cambiados. El búfer mide
// justo lo que el paquete: un byte leído de más, ASan lo detecta.
TEST(PackageFormatProperty, MutatedPackagesNeverPointOutside) {
    constexpr int runs = 10'000;
    mz::test::property_rng rng;
    const bytes good = two_entry_package();
    int accepted = 0;
    for (int run = 0; run < runs; ++run) {
        bytes file = good;
        const std::uint32_t mutations = 1 + (rng.next_u32() % 4U);
        for (std::uint32_t m = 0; m < mutations; ++m) {
            file[rng.next_u32() % first_resource] = static_cast<std::byte>(rng.next_u32());
        }
        const auto package = read(file);
        if (!package.has_value()) {
            continue;
        }
        ++accepted;
        std::uint64_t previous_end = entry_at(package.value().entry_count());
        for (std::size_t i = 0; i < package.value().entry_count(); ++i) {
            const package_entry entry = package.value().entry(i);
            ASSERT_TRUE(is_resource_name(entry.name()));
            ASSERT_GE(entry.m_offset, previous_end);
            ASSERT_LE(entry.m_offset, file.size());
            ASSERT_LE(entry.m_size, file.size() - entry.m_offset);
            previous_end = entry.m_offset + entry.m_size;
        }
    }
    // Un nombre cambiado sigue siendo válido: si ninguno pasó, el test no revisó nada.
    EXPECT_GT(accepted, 0);
}

} // namespace
