#include "mz/slicing/piece_store.h"

#include "test_meshes.h"

#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/vec.h"
#include "mz/slicing/cut.h"
#include "mz/slicing/pieces.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace {

using mz::core::mesh_vertex;
using mz::core::plane;
using mz::core::vec3;
using mz::slicing::mesh_pieces;
using mz::slicing::piece;
using mz::slicing::piece_geometry;
using mz::slicing::piece_handle;
using mz::slicing::piece_store;
using mz::test::slicing_memory;

constexpr std::uint32_t kib = std::uint32_t{1} << 10U;

mesh_pieces sliced(const mz::test::test_mesh &mesh, const plane &by, slicing_memory &memory) {
    return mz::slicing::cut_mesh(mesh.view(), by, memory.m_out, memory.m_scratch).value();
}

mesh_pieces halves_of_a_cube(slicing_memory &memory) {
    return sliced(mz::test::cube(), plane{{0.0F, 1.0F, 0.0F}, 0.0F}, memory);
}

void expect_same(const piece_geometry *stored, const mesh_pieces &cut, const piece &one) {
    ASSERT_NE(stored, nullptr);
    const auto vertices = cut.m_vertices.span().subspan(one.m_first_vertex, one.m_vertex_count);
    ASSERT_EQ(stored->m_vertices.size(), vertices.size());
    EXPECT_TRUE(vertices.empty() || std::memcmp(stored->m_vertices.data(), vertices.data(),
                                                vertices.size_bytes()) == 0);
    EXPECT_TRUE(std::ranges::equal(
        stored->m_model_indices,
        cut.m_model_indices.span().subspan(one.m_first_model_index, one.m_model_index_count)));
    EXPECT_TRUE(std::ranges::equal(
        stored->m_indices, cut.m_indices.span().subspan(
                               one.m_first_index, one.m_skin_index_count + one.m_cap_index_count)));
}

// La salida del corte vive en la arena del paso: el almacén tiene que copiarla, no apuntarle.
TEST(PieceStoreTest, KeepsEachPieceAfterTheCutIsGone) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 8};
    piece_handle below;
    piece_handle above;
    {
        const mesh_pieces cut = halves_of_a_cube(memory);
        below = store.create(cut, cut.m_pieces[0]);
        above = store.create(cut, cut.m_pieces[1]);
    }
    memory.m_out.reset();
    constexpr std::size_t whole_cut = std::size_t{64} * kib;
    std::memset(memory.m_out.allocate(whole_cut, 16), 0xAB, whole_cut);

    // El mismo corte, hecho de nuevo en otra memoria.
    slicing_memory again;
    const mesh_pieces expected = halves_of_a_cube(again);
    expect_same(store.get(below), expected, expected.m_pieces[0]);
    expect_same(store.get(above), expected, expected.m_pieces[1]);
    EXPECT_EQ(store.size(), 2U);
}

// Dos cubos separados, y el plano cruza uno solo: el otro queda entero, sin vértices propios.
TEST(PieceStoreTest, KeepsAPieceThePlaneDidNotTouch) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 8};
    const mesh_pieces cut =
        sliced(mz::test::joined(mz::test::cube(), mz::test::cube(), {0.0F, 5.0F, 0.0F}),
               plane{{0.0F, 1.0F, 0.0F}, 0.0F}, memory);
    ASSERT_EQ(cut.m_pieces.size(), 3U);
    const piece &whole = cut.m_pieces[2];
    ASSERT_EQ(whole.m_vertex_count, 0U);

    expect_same(store.get(store.create(cut, whole)), cut, whole);
}

TEST(PieceStoreTest, DestroyReturnsTheMemory) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 8};
    const mesh_pieces cut = halves_of_a_cube(memory);
    const piece_handle first = store.create(cut, cut.m_pieces[0]);
    const std::uint32_t one_piece = store.used();
    const piece_handle second = store.create(cut, cut.m_pieces[1]);
    const std::uint32_t both = store.used();
    EXPECT_GT(both, one_piece);

    store.destroy(second);
    EXPECT_EQ(store.used(), one_piece);
    EXPECT_EQ(store.peak(), both);
    EXPECT_EQ(store.get(second), nullptr);
    expect_same(store.get(first), cut, cut.m_pieces[0]);
    store.destroy(first);
    EXPECT_EQ(store.used(), 0U);
    EXPECT_EQ(store.size(), 0U);
}

// Para quien recorre el almacén por lugar, como el render al comparar con lo que ya subió.
TEST(PieceStoreTest, HandleAtNamesTheLivePieces) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 3};
    const mesh_pieces cut = halves_of_a_cube(memory);
    const piece_handle first = store.create(cut, cut.m_pieces[0]);
    const piece_handle second = store.create(cut, cut.m_pieces[1]);
    store.destroy(first);

    EXPECT_EQ(store.capacity(), 3U);
    EXPECT_TRUE(store.handle_at(first.index()).is_null());
    EXPECT_EQ(store.handle_at(second.index()), second);
}

TEST(PieceStoreDeathTest, DestroyingTwiceAborts) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 8};
    const mesh_pieces cut = halves_of_a_cube(memory);
    const piece_handle old = store.create(cut, cut.m_pieces[0]);
    store.destroy(old);
    EXPECT_DEATH(store.destroy(old), "almacén de pedazos: destroy de un pedazo que ya no existe");
}

TEST(PieceStoreDeathTest, AtOfADestroyedPieceAborts) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 8};
    const mesh_pieces cut = halves_of_a_cube(memory);
    const piece_handle old = store.create(cut, cut.m_pieces[0]);
    EXPECT_EQ(&store.at(old), store.get(old));
    store.destroy(old);
    EXPECT_DEATH(static_cast<void>(store.at(old)), "at de un handle que no está vivo");
}

// Su tamaño es un contrato: el juego descarta pedazos antes de llegar.
TEST(PieceStoreDeathTest, TooManyPiecesAbort) {
    slicing_memory memory;
    slicing_memory permanent;
    piece_store store{permanent.m_out, 64 * kib, 1};
    const mesh_pieces cut = halves_of_a_cube(memory);
    static_cast<void>(store.create(cut, cut.m_pieces[0]));
    EXPECT_DEATH(static_cast<void>(store.create(cut, cut.m_pieces[1])), "almacén de pedazos lleno");
}

TEST(PieceStoreDeathTest, TooManyBytesAbort) {
    slicing_memory memory;
    slicing_memory permanent;
    // La mitad del cubo mide 1016 bytes: 28 vértices, 6 índices sobre el modelo y 54 propios.
    // Entra una, y la otra no.
    piece_store store{permanent.m_out, 1536, 8};
    const mesh_pieces cut = halves_of_a_cube(memory);
    static_cast<void>(store.create(cut, cut.m_pieces[0]));
    const std::string peak = std::to_string(store.peak());
    EXPECT_DEATH(static_cast<void>(store.create(cut, cut.m_pieces[1])),
                 "almacén de pedazos lleno: pide 1016 bytes, usa .* de 1536, pico " + peak);
}

} // namespace
