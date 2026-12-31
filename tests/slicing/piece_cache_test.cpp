// La caché con números en vez de memoria de la GPU: lo que se arma a partir de cada pedazo es
// cuántas veces se armó algo hasta ahí.

#include "mz/slicing/piece_cache.h"

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/slicing/cut.h"
#include "mz/slicing/piece_store.h"
#include "mz/slicing/pieces.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

using mz::core::plane;
using mz::slicing::mesh_pieces;
using mz::slicing::piece_cache;
using mz::slicing::piece_geometry;
using mz::slicing::piece_handle;
using mz::slicing::piece_store;
using mz::test::slicing_memory;

constexpr std::uint32_t max_pieces = 4;

class PieceCacheTest : public testing::Test {
protected:
    void add_missing() {
        m_cache.add_missing(m_store, [&](const piece_geometry &) { return ++m_made; });
    }

    // Lo que hace el juego en cada frame. Devuelve lo que se soltó.
    std::vector<int> sync() {
        std::vector<int> dropped;
        m_cache.drop_dead(m_store, [&](int old) { dropped.push_back(old); });
        add_missing();
        return dropped;
    }

    [[nodiscard]] std::uint32_t missing() const {
        std::uint32_t count = 0;
        m_cache.for_each_missing(m_store, [&](const piece_geometry &) { ++count; });
        return count;
    }

    piece_handle create(std::uint32_t which) {
        return m_store.create(m_cut, m_cut.m_pieces[which]);
    }

    slicing_memory m_memory;
    slicing_memory m_permanent;
    mesh_pieces m_cut =
        mz::slicing::cut_mesh(mz::test::cube().view(), plane{{0.0F, 1.0F, 0.0F}, 0.0F},
                              m_memory.m_out, m_memory.m_scratch)
            .value();
    piece_store m_store{m_permanent.m_out, std::uint32_t{64} << 10U, max_pieces};
    piece_cache<int> m_cache{m_permanent.m_out, max_pieces};
    int m_made = 0;
};

TEST_F(PieceCacheTest, MakesOnePerPieceAndOnlyOnce) {
    const piece_handle first = create(0);
    const piece_handle second = create(1);
    EXPECT_EQ(missing(), 2U);
    EXPECT_EQ(m_cache.get(first), nullptr);

    EXPECT_TRUE(sync().empty());
    EXPECT_EQ(missing(), 0U);
    ASSERT_NE(m_cache.get(first), nullptr);
    ASSERT_NE(m_cache.get(second), nullptr);
    EXPECT_EQ(*m_cache.get(first), 1);
    EXPECT_EQ(*m_cache.get(second), 2);

    EXPECT_TRUE(sync().empty());
    EXPECT_EQ(m_made, 2);
}

TEST_F(PieceCacheTest, GivesTheGeometryOfEachPiece) {
    const piece_handle first = create(0);
    const piece_geometry *seen = nullptr;
    m_cache.add_missing(m_store, [&](const piece_geometry &geometry) {
        seen = &geometry;
        return 0;
    });
    EXPECT_EQ(seen, m_store.get(first));
}

TEST_F(PieceCacheTest, DropsWhatNoLongerExists) {
    const piece_handle first = create(0);
    const piece_handle second = create(1);
    sync();

    m_store.destroy(first);
    // Un pedazo muerto que todavía no se soltó no cuenta como nuevo.
    EXPECT_EQ(missing(), 0U);
    EXPECT_EQ(sync(), std::vector{1});
    EXPECT_EQ(m_cache.get(first), nullptr);
    EXPECT_NE(m_cache.get(second), nullptr);
    // Una sola vez.
    EXPECT_TRUE(sync().empty());
}

// El pedazo nuevo ocupa el lugar del viejo: sin la generación del handle, se dibujaría el viejo.
TEST_F(PieceCacheTest, NoticesThatAPlaceWasReused) {
    const piece_handle old = create(0);
    sync();
    m_store.destroy(old);
    const piece_handle fresh = create(1);
    ASSERT_EQ(fresh.index(), old.index());

    EXPECT_EQ(sync(), std::vector{1});
    EXPECT_EQ(m_cache.get(old), nullptr);
    ASSERT_NE(m_cache.get(fresh), nullptr);
    EXPECT_EQ(*m_cache.get(fresh), 2);
}

// Con 8 pasos en un frame, un pedazo puede nacer y morir sin que nadie lo dibuje.
TEST_F(PieceCacheTest, NeverSeesAPieceThatLivedBetweenTwoCalls) {
    m_store.destroy(create(0));
    EXPECT_TRUE(sync().empty());
    EXPECT_EQ(m_made, 0);
}

TEST_F(PieceCacheTest, ClearDropsEverything) {
    const piece_handle first = create(0);
    static_cast<void>(create(1));
    sync();

    std::vector<int> dropped;
    m_cache.clear([&](int old) { dropped.push_back(old); });
    EXPECT_EQ(dropped, (std::vector{1, 2}));
    EXPECT_EQ(m_cache.get(first), nullptr);
    m_cache.clear([&](int old) { dropped.push_back(old); });
    EXPECT_EQ(dropped.size(), 2U);
}

TEST_F(PieceCacheTest, DoesNotKnowTheNullHandle) {
    sync();
    EXPECT_EQ(m_cache.get(piece_handle{}), nullptr);
}

// Un handle de otro almacén, más grande, apunta más allá del final de esta caché.
TEST_F(PieceCacheTest, DoesNotKnowAHandlePastItsEnd) {
    piece_store bigger{m_permanent.m_out, std::uint32_t{64} << 10U, max_pieces + 1};
    piece_handle last;
    for (std::uint32_t i = 0; i <= max_pieces; ++i) {
        last = bigger.create(m_cut, m_cut.m_pieces[0]);
    }
    ASSERT_EQ(last.index(), max_pieces);
    EXPECT_EQ(m_cache.get(last), nullptr);
}

class PieceCacheDeathTest : public PieceCacheTest {};

// Con otra capacidad, los pedazos del final no se dibujarían nunca, sin aviso.
TEST_F(PieceCacheDeathTest, AStoreOfAnotherCapacityAborts) {
    piece_cache<int> small{m_permanent.m_out, max_pieces - 1};
    EXPECT_DEATH(small.drop_dead(m_store, [](int) {}),
                 "caché de pedazos: tiene lugar para 3 y el almacén, para 4");
}

// Armar el nuevo encima del viejo perdería la memoria del viejo.
TEST_F(PieceCacheDeathTest, AddingBeforeDroppingAborts) {
    const piece_handle old = create(0);
    sync();
    m_store.destroy(old);
    static_cast<void>(create(1));
    EXPECT_DEATH(add_missing(), "add_missing antes de drop_dead, en el lugar 0");
}

} // namespace
