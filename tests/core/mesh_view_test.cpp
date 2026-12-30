#include "mz/core/asset_format.h"
#include "mz/core/mesh_format.h"
#include "mz/core/mesh_view.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace {

using mz::core::asset_kind;
using mz::core::mesh_error;
using mz::core::mesh_submesh;
using mz::core::mesh_vertex;
using mz::core::mesh_view;
using mz::core::read_asset;
using mz::core::read_mesh;
using mz::core::section_input;
using mz::core::section_kind;

// Las secciones de una malla, para romper una y dejar bien las demás. De fábrica es un cuadrado:
// cuatro vértices y dos triángulos, cada uno en su submalla.
struct mesh_sections {
    std::vector<mesh_vertex> m_vertices = std::vector<mesh_vertex>(4);
    std::vector<std::uint32_t> m_indices{0, 1, 2, 0, 2, 3};
    std::vector<mesh_submesh> m_submeshes{{.m_first_index = 0, .m_index_count = 3},
                                          {.m_first_index = 3, .m_index_count = 3}};
    std::vector<std::uint32_t> m_weld{0, 1, 2, 3};
    std::vector<std::uint32_t> m_shells{0, 0, 0, 0};

    [[nodiscard]] std::vector<section_input> inputs() const {
        return {
            {.m_kind = section_kind::mesh_vertices,
             .m_bytes = std::as_bytes(std::span{m_vertices})},
            {.m_kind = section_kind::mesh_indices, .m_bytes = std::as_bytes(std::span{m_indices})},
            {.m_kind = section_kind::mesh_submeshes,
             .m_bytes = std::as_bytes(std::span{m_submeshes})},
            {.m_kind = section_kind::mesh_weld, .m_bytes = std::as_bytes(std::span{m_weld})},
            {.m_kind = section_kind::mesh_shells, .m_bytes = std::as_bytes(std::span{m_shells})}};
    }
};

std::vector<std::byte> written(const std::vector<section_input> &sections,
                               asset_kind kind = asset_kind::mesh) {
    std::vector<std::byte> bytes(mz::core::asset_size(sections));
    mz::core::write_asset(bytes, kind, sections);
    return bytes;
}

// El error de leer esos bytes, o vacío si la malla se aceptó.
std::optional<mesh_error> error_of(const std::vector<std::byte> &bytes) {
    const auto mesh = read_mesh(read_asset(bytes).value());
    return mesh ? std::nullopt : std::optional{mesh.error()};
}

std::optional<mesh_error> error_of(const mesh_sections &sections) {
    return error_of(written(sections.inputs()));
}

TEST(MeshViewTest, GivesEverySectionWithItsType) {
    mesh_sections sections;
    sections.m_vertices[3].m_position = {1.0F, 2.0F, 3.0F};
    sections.m_weld = {0, 1, 2, 1};
    sections.m_shells = {0, 0, 0, 1};
    const std::vector<std::byte> bytes = written(sections.inputs());

    const auto read = read_mesh(read_asset(bytes).value());
    ASSERT_TRUE(read.has_value());
    const mesh_view &mesh = read.value();

    ASSERT_EQ(mesh.m_vertices.size(), 4U);
    EXPECT_FLOAT_EQ(mesh.m_vertices[3].m_position.m_y, 2.0F);
    EXPECT_TRUE(std::ranges::equal(mesh.m_indices, sections.m_indices));
    ASSERT_EQ(mesh.m_submeshes.size(), 2U);
    EXPECT_EQ(mesh.m_submeshes[1].m_first_index, 3U);
    EXPECT_TRUE(std::ranges::equal(mesh.m_weld, sections.m_weld));
    EXPECT_TRUE(std::ranges::equal(mesh.m_shells, sections.m_shells));
}

// La malla se usa tal como llegó: nada se copia.
TEST(MeshViewTest, PointsToTheBytesOfTheAsset) {
    const std::vector<std::byte> bytes = written(mesh_sections{}.inputs());
    const auto asset = read_asset(bytes);
    const auto mesh = read_mesh(asset.value());
    ASSERT_TRUE(mesh.has_value());
    EXPECT_EQ(std::as_bytes(mesh.value().m_vertices).data(),
              asset.value().section(0).m_bytes.data());
}

TEST(MeshViewTest, RejectsAnAssetThatIsNotAMesh) {
    EXPECT_EQ(error_of(written(mesh_sections{}.inputs(), asset_kind::none)),
              mesh_error::not_a_mesh);
}

TEST(MeshViewTest, RejectsAMissingSection) {
    const mesh_sections sections;
    for (std::size_t i = 0; i < sections.inputs().size(); ++i) {
        SCOPED_TRACE(i);
        std::vector<section_input> inputs = sections.inputs();
        inputs.erase(inputs.begin() + static_cast<std::ptrdiff_t>(i));
        EXPECT_EQ(error_of(written(inputs)), mesh_error::missing_section);
    }
}

TEST(MeshViewTest, RejectsAnEmptySection) {
    const mesh_sections sections;
    for (std::size_t i = 0; i < sections.inputs().size(); ++i) {
        SCOPED_TRACE(i);
        std::vector<section_input> inputs = sections.inputs();
        inputs[i].m_bytes = {};
        EXPECT_EQ(error_of(written(inputs)), mesh_error::bad_section_size);
    }
}

// Un byte de menos: el último elemento quedó cortado.
TEST(MeshViewTest, RejectsASectionWithATruncatedElement) {
    const mesh_sections sections;
    for (std::size_t i = 0; i < sections.inputs().size(); ++i) {
        SCOPED_TRACE(i);
        std::vector<section_input> inputs = sections.inputs();
        inputs[i].m_bytes = inputs[i].m_bytes.first(inputs[i].m_bytes.size() - 1);
        EXPECT_EQ(error_of(written(inputs)), mesh_error::bad_section_size);
    }
}

TEST(MeshViewTest, RejectsAnIncompleteTriangle) {
    mesh_sections sections;
    sections.m_indices.pop_back();
    sections.m_submeshes = {{.m_first_index = 0, .m_index_count = 3}};
    EXPECT_EQ(error_of(sections), mesh_error::bad_section_size);
}

// Las dos van en paralelo a los vértices.
TEST(MeshViewTest, RejectsWeldAndShellsOfAnotherLength) {
    mesh_sections short_weld;
    short_weld.m_weld.pop_back();
    EXPECT_EQ(error_of(short_weld), mesh_error::bad_section_size);

    mesh_sections long_shells;
    long_shells.m_shells.push_back(0);
    EXPECT_EQ(error_of(long_shells), mesh_error::bad_section_size);
}

// La GPU leería después del final del buffer. 4 es el primero que no existe.
TEST(MeshViewTest, RejectsAnIndexPastTheVertices) {
    mesh_sections sections;
    sections.m_indices.back() = 4;
    EXPECT_EQ(error_of(sections), mesh_error::index_out_of_range);
}

TEST(MeshViewTest, RejectsAWeldOrAShellPastTheVertices) {
    mesh_sections bad_weld;
    bad_weld.m_weld.back() = 4;
    EXPECT_EQ(error_of(bad_weld), mesh_error::index_out_of_range);

    mesh_sections bad_shell;
    bad_shell.m_shells.back() = 4;
    EXPECT_EQ(error_of(bad_shell), mesh_error::index_out_of_range);
}

TEST(MeshViewTest, RejectsASubmeshPastTheIndices) {
    mesh_sections too_long;
    too_long.m_submeshes.back() = {.m_first_index = 3, .m_index_count = 4};
    EXPECT_EQ(error_of(too_long), mesh_error::submesh_out_of_range);

    mesh_sections too_far;
    too_far.m_submeshes.back() = {.m_first_index = 7, .m_index_count = 0};
    EXPECT_EQ(error_of(too_far), mesh_error::submesh_out_of_range);
}

// Sumados en 32 bits, estos dos dan 2, y el tramo parecería caber.
TEST(MeshViewTest, RejectsASubmeshWhoseEndWrapsAround) {
    mesh_sections sections;
    sections.m_submeshes.back() = {.m_first_index = 3,
                                   .m_index_count = std::numeric_limits<std::uint32_t>::max()};
    EXPECT_EQ(error_of(sections), mesh_error::submesh_out_of_range);
}

// Cambia uno de los números que después indexan algo. Casi siempre por uno chico, que cae cerca
// del límite; si no, por uno de los más grandes de 32 bits, con los que una suma da la vuelta.
void change_a_number(mesh_sections &sections, mz::test::property_rng &rng) {
    const std::uint32_t small = rng.next_u32() % 8U;
    const std::uint32_t value =
        rng.next_u32() % 4U == 0 ? std::numeric_limits<std::uint32_t>::max() - small : small;
    const std::uint32_t place = rng.next_u32();
    switch (rng.next_u32() % 5U) {
    case 0:
        sections.m_indices[place % sections.m_indices.size()] = value;
        break;
    case 1:
        sections.m_weld[place % sections.m_weld.size()] = value;
        break;
    case 2:
        sections.m_shells[place % sections.m_shells.size()] = value;
        break;
    case 3:
        sections.m_submeshes[place % sections.m_submeshes.size()].m_first_index = value;
        break;
    default:
        sections.m_submeshes[place % sections.m_submeshes.size()].m_index_count = value;
        break;
    }
}

// Si todo lo que se va a leer existe. La suma va en 64 bits, donde no da la vuelta.
bool stays_inside(const mesh_sections &sections) {
    const auto is_a_vertex = [&](std::uint32_t value) {
        return value < sections.m_vertices.size();
    };
    return std::ranges::all_of(sections.m_indices, is_a_vertex) &&
           std::ranges::all_of(sections.m_weld, is_a_vertex) &&
           std::ranges::all_of(sections.m_shells, is_a_vertex) &&
           std::ranges::all_of(sections.m_submeshes, [&](const mesh_submesh &each) {
               return std::uint64_t{each.m_first_index} + each.m_index_count <=
                      sections.m_indices.size();
           });
}

// Una malla válida con algunos números cambiados: se acepta solo si nada apunta afuera.
TEST(MeshViewProperty, AcceptsOnlyWhatStaysInside) {
    constexpr int runs = 2000;
    mz::test::property_rng rng;
    int accepted = 0;
    for (int run = 0; run < runs; ++run) {
        mesh_sections sections;
        const std::uint32_t changes = 1 + (rng.next_u32() % 3U);
        for (std::uint32_t i = 0; i < changes; ++i) {
            change_a_number(sections, rng);
        }
        const bool inside = stays_inside(sections);
        ASSERT_EQ(!error_of(sections).has_value(), inside) << "corrida " << run;
        accepted += inside ? 1 : 0;
    }
    // Las dos respuestas salieron muchas veces: el test no pasa por falta de casos.
    EXPECT_GT(accepted, runs / 10);
    EXPECT_LT(accepted, runs * 9 / 10);
}

} // namespace
