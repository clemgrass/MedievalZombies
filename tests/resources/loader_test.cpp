#include "mz/core/arena.h"
#include "mz/core/asset_format.h"
#include "mz/core/package_format.h"
#include "mz/core/region.h"
#include "mz/platform/file.h"
#include "mz/resources/loader.h"
#include "mz/test/diagram_example.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::asset_error;
using mz::core::asset_kind;
using mz::core::asset_view;
using mz::core::package_error;
using mz::core::package_input;
using mz::core::region;
using mz::core::section_input;
using mz::core::section_kind;
using mz::core::section_view;
using mz::platform::file_error;
using mz::resources::load_error;
using mz::resources::loader;

using bytes = std::vector<std::byte>;

constexpr std::string_view output_folder{MZ_RESOURCES_OUTPUT};

arena make_arena() {
    auto block = region::create("arena del test", std::size_t{1} << 20U);
    return arena{std::move(block).value()};
}

std::string output_path(std::string_view name) {
    return std::string{output_folder} + "/" + std::string{name};
}

// Un asset con una sección de vértices que tiene estos bytes.
bytes asset_with(std::span<const std::byte> payload) {
    const std::array sections{
        section_input{.m_kind = section_kind::mesh_vertices, .m_bytes = payload}};
    bytes out(mz::core::asset_size(sections));
    mz::core::write_asset(out, asset_kind::mesh, sections);
    return out;
}

constexpr std::array payload_a{std::byte{1}, std::byte{2}, std::byte{3}};
constexpr std::array payload_b{std::byte{7}, std::byte{8}};

// Escribe un paquete en la carpeta de salida y devuelve su ruta. Cada test usa un nombre
// propio: CTest los corre en paralelo.
std::string written_package(std::string_view file_name, std::span<const package_input> inputs) {
    bytes out(mz::core::package_size(inputs));
    mz::core::write_package(out, inputs);
    std::string path = output_path(file_name);
    EXPECT_TRUE(mz::test::write_file(path, out));
    return path;
}

// Un paquete con dos assets, a.mzasset (payload_a) y b.mzasset (payload_b).
std::string two_asset_package(std::string_view file_name) {
    const bytes a = asset_with(payload_a);
    const bytes b = asset_with(payload_b);
    return written_package(file_name,
                           std::array{package_input{.m_name = "a.mzasset", .m_bytes = a},
                                      package_input{.m_name = "b.mzasset", .m_bytes = b}});
}

// Los bytes de la sección de vértices, o ninguno si no se cargó.
bytes vertices_of(const mz::core::result<asset_view, load_error> &asset) {
    if (!asset.has_value()) {
        return {};
    }
    const std::optional<section_view> found = asset.value().find(section_kind::mesh_vertices);
    return found.has_value() ? bytes(found->m_bytes.begin(), found->m_bytes.end()) : bytes{};
}

bytes copy_of(std::span<const std::byte> source) { return {source.begin(), source.end()}; }

void expect_load_error(const loader &source, std::string_view name, load_error expected) {
    arena memory = make_arena();
    static_cast<void>(memory.allocate(100, 1));
    const auto asset = source.load(name, memory);
    ASSERT_FALSE(asset.has_value());
    EXPECT_EQ(asset.error(), expected);
    // Una carga que falla no ocupa la arena: nadie la liberaría.
    EXPECT_EQ(memory.used(), 100U);
}

void expect_open_error(const std::string &path, load_error expected) {
    arena memory = make_arena();
    const auto source = loader::open_package(path.c_str(), memory);
    ASSERT_FALSE(source.has_value());
    EXPECT_EQ(source.error(), expected);
    EXPECT_EQ(memory.used(), 0U);
}

// Un archivo de sysfs dice que mide 4096 bytes y al leerlo entrega unos pocos. Es la forma de
// tener, sin una carrera, un archivo que termina antes que el tamaño que vio open_file.
constexpr std::string_view short_file_folder{"/sys/devices/system/cpu"};
constexpr std::string_view short_file_name{"online"};

// --- Archivos sueltos ---

TEST(LooseLoaderTest, LoadsAnAssetFromItsFolder) {
    ASSERT_TRUE(mz::test::write_file(output_path("loads.mzasset"), asset_with(payload_a)));
    arena memory = make_arena();
    const auto asset = loader{output_folder}.load("loads.mzasset", memory);
    EXPECT_EQ(vertices_of(asset), copy_of(payload_a));
}

TEST(LooseLoaderTest, MissingFileIsNotFound) {
    expect_load_error(loader{output_folder}, "missing.mzasset", file_error::not_found);
}

TEST(LooseLoaderTest, FileThatEndsEarlyIsAnError) {
    expect_load_error(loader{short_file_folder}, short_file_name, file_error::end_of_file);
}

TEST(LooseLoaderTest, BrokenAssetIsAnError) {
    bytes file = asset_with(payload_a);
    file.pop_back();
    ASSERT_TRUE(mz::test::write_file(output_path("broken.mzasset"), file));
    expect_load_error(loader{output_folder}, "broken.mzasset", asset_error::size_mismatch);
}

TEST(LooseLoaderTest, LeavesNoOpenDescriptors) {
    ASSERT_TRUE(mz::test::write_file(output_path("closed.mzasset"), asset_with(payload_a)));
    arena memory = make_arena();
    const std::ptrdiff_t before = mz::test::open_descriptors();
    EXPECT_TRUE(loader{output_folder}.load("closed.mzasset", memory).has_value());
    EXPECT_FALSE(loader{short_file_folder}.load(short_file_name, memory).has_value());
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

// --- El paquete ---

TEST(PackageLoaderTest, LoadsEachAssetByItsName) {
    arena memory = make_arena();
    const auto source = loader::open_package(two_asset_package("two.mzpack").c_str(), memory);
    ASSERT_TRUE(source.has_value());
    EXPECT_EQ(vertices_of(source.value().load("b.mzasset", memory)), copy_of(payload_b));
    EXPECT_EQ(vertices_of(source.value().load("a.mzasset", memory)), copy_of(payload_a));
}

TEST(PackageLoaderTest, NameThatIsNotInThePackageIsNotFound) {
    arena memory = make_arena();
    const auto source = loader::open_package(two_asset_package("absent.mzpack").c_str(), memory);
    ASSERT_TRUE(source.has_value());
    expect_load_error(source.value(), "c.mzasset", file_error::not_found);
}

// El paquete es válido, y lo que hay adentro de la entrada no.
TEST(PackageLoaderTest, BrokenAssetInsideIsAnError) {
    arena memory = make_arena();
    const auto source = loader::open_package(
        written_package("broken.mzpack",
                        std::array{package_input{.m_name = "a.mzasset", .m_bytes = payload_a}})
            .c_str(),
        memory);
    ASSERT_TRUE(source.has_value());
    expect_load_error(source.value(), "a.mzasset", asset_error::too_small);
}

// El archivo se corta después de abrirlo, cuando la tabla ya se validó.
TEST(PackageLoaderTest, PackageCutAfterOpeningIsAnError) {
    const std::string path = two_asset_package("cut.mzpack");
    arena memory = make_arena();
    const auto source = loader::open_package(path.c_str(), memory);
    ASSERT_TRUE(source.has_value());
    std::filesystem::resize_file(path, std::filesystem::file_size(path) - 1);
    expect_load_error(source.value(), "b.mzasset", file_error::end_of_file);
}

TEST(PackageLoaderTest, MissingPackageIsNotFound) {
    expect_open_error(output_path("missing.mzpack"), file_error::not_found);
}

TEST(PackageLoaderTest, PackageThatEndsEarlyIsAnError) {
    expect_open_error(std::string{short_file_folder} + "/" + std::string{short_file_name},
                      file_error::end_of_file);
}

TEST(PackageLoaderTest, TruncatedPackageIsAnError) {
    const std::string path = two_asset_package("truncated.mzpack");
    std::filesystem::resize_file(path, std::filesystem::file_size(path) - 1);
    expect_open_error(path, package_error::size_mismatch);
}

// Un descriptor mientras vive, también después de moverlo, y ninguno al destruirlo.
TEST(PackageLoaderTest, KeepsOneDescriptorWhileItLives) {
    const std::string path = two_asset_package("lifetime.mzpack");
    arena memory = make_arena();
    const std::ptrdiff_t before = mz::test::open_descriptors();
    {
        auto opened = loader::open_package(path.c_str(), memory);
        ASSERT_TRUE(opened.has_value());
        const loader moved{std::move(opened).value()};
        EXPECT_EQ(mz::test::open_descriptors(), before + 1);
        EXPECT_EQ(vertices_of(moved.load("a.mzasset", memory)), copy_of(payload_a));
    }
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

TEST(PackageLoaderTest, RejectedPackageLeavesNoOpenDescriptors) {
    const std::string path = output_path("rejected.mzpack");
    ASSERT_TRUE(mz::test::write_file(path, payload_a));
    const std::ptrdiff_t before = mz::test::open_descriptors();
    expect_open_error(path, package_error::too_small);
    expect_open_error(std::string{short_file_folder} + "/" + std::string{short_file_name},
                      file_error::end_of_file);
    EXPECT_EQ(mz::test::open_descriptors(), before);
}

// --- Los modelos del juego, como los cocina el build ---

#ifdef MZ_COOKED_FOLDER

constexpr std::array models{std::string_view{"models/room.mzasset"},
                            std::string_view{"models/training_post.mzasset"}};

TEST(CookedModelsTest, LoadFromTheCookedFolder) {
    arena memory = make_arena();
    const loader source{mz::resources::cooked_folder};
    for (const std::string_view name : models) {
        const auto asset = source.load(name, memory);
        ASSERT_TRUE(asset.has_value()) << name;
        EXPECT_EQ(asset.value().kind(), asset_kind::mesh);
        EXPECT_FALSE(vertices_of(asset).empty());
    }
}

// El mismo nombre da los mismos bytes por los dos caminos.
TEST(CookedModelsTest, AreTheSameFromAPackage) {
    std::array<bytes, models.size()> files;
    std::array<package_input, models.size()> inputs;
    for (std::size_t i = 0; i < models.size(); ++i) {
        files.at(i) = mz::test::read_file(std::string{mz::resources::cooked_folder} + "/" +
                                          std::string{models.at(i)});
        inputs.at(i) = {.m_name = models.at(i), .m_bytes = files.at(i)};
    }
    arena memory = make_arena();
    const auto packed =
        loader::open_package(written_package("models.mzpack", inputs).c_str(), memory);
    ASSERT_TRUE(packed.has_value());
    const loader loose{mz::resources::cooked_folder};
    for (const std::string_view name : models) {
        const bytes expected = vertices_of(loose.load(name, memory));
        EXPECT_FALSE(expected.empty());
        EXPECT_EQ(vertices_of(packed.value().load(name, memory)), expected);
    }
}

#endif

// --- El ejemplo del diagrama (docs/resources/diagramas/carga.d2) ---

// El paquete de dos assets, del que se carga el segundo.
TEST(ResourcesDiagramTest, WritesTheDiagramExample) {
    const std::string path = two_asset_package("diagram.mzpack");
    const bytes file = mz::test::read_file(path);
    const auto table = mz::core::read_package(file, file.size());
    ASSERT_TRUE(table.has_value());
    std::string entries;
    for (std::size_t i = 0; i < table.value().entry_count(); ++i) {
        const auto entry = table.value().entry(i);
        entries +=
            std::format("\\n{}: {} bytes desde el {}", entry.name(), entry.m_size, entry.m_offset);
    }

    arena memory = make_arena();
    const auto source = loader::open_package(path.c_str(), memory);
    ASSERT_TRUE(source.has_value());
    const std::size_t table_bytes = memory.used();
    const auto asset = source.value().load("b.mzasset", memory);
    ASSERT_TRUE(asset.has_value());
    const auto chosen = table.value().find("b.mzasset").value_or(mz::core::package_entry{});

    const std::string example = std::format(
        "# Generado por ResourcesDiagramTest.WritesTheDiagramExample\n"
        "# (tests/resources/loader_test.cpp). No se edita a mano.\n"
        "example_file: \"un paquete de {} bytes\\ncon dos assets\" {{class: example}}\n"
        "example_package_view: \"{} entradas:{}\" {{class: example}}\n"
        "example_string_view: \"b.mzasset\" {{class: example}}\n"
        "example_package_entry: \"{} bytes desde el {}\" {{class: example}}\n"
        "example_arena: \"{} bytes al abrir el paquete\\n(entero: mide menos de {});\\n"
        "{} después de cargar el asset\" {{class: example}}\n"
        "example_asset_view: \"{} sección,\\n{} bytes de vértices\" {{class: example}}\n",
        file.size(), table.value().entry_count(), entries, chosen.m_size, chosen.m_offset,
        table_bytes, mz::core::package_max_table_size, memory.used(), asset.value().section_count(),
        vertices_of(asset).size());
    mz::test::expect_diagram_example("carga.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

// --- Errores del programador: abortan en todos los builds ---

// 48 bytes: el archivo suelto existiría sin problema, pero en el paquete no cabe.
TEST(LoaderDeathTest, NameThatWouldNotFitInAPackageAborts) {
    arena memory = make_arena();
    const loader source{output_folder};
    const std::string name(mz::core::resource_name_size, 'a');
    EXPECT_DEATH(static_cast<void>(source.load(name, memory)), "no es un nombre de recurso");
}

TEST(LoaderDeathTest, FolderThatIsTooLongAborts) {
    const std::string folder(loader::max_folder_size + 1, 'a');
    EXPECT_DEATH(loader{folder}, "mide 1025 bytes \\(el máximo es 1024\\)");
}

} // namespace
