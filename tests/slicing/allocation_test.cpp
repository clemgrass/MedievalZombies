// El corte corre dentro del frame, y ahí toda la memoria sale de las arenas: un corte entero no
// llama a operator new.

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/slicing/cut.h"
#include "mz/slicing/piece_store.h"
#include "mz/slicing/pieces.h"
#include "mz/test/counting_new.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace {

using mz::core::plane;
using mz::test::allocations;

// Sin este, el de abajo pasaría aunque el contador no funcionara.
TEST(SlicingAllocationTest, TheCounterSeesAnAllocation) {
    const std::size_t before = allocations;
    // Por un puntero volátil: si no, el compilador puede quitar un new que nadie usa.
    int *volatile kept = std::make_unique<int>(1).release();
    const std::unique_ptr<int> owner{kept};
    EXPECT_EQ(allocations, before + 1);
}

TEST(SlicingAllocationTest, ACutTakesAllItsMemoryFromTheArenas) {
    mz::test::slicing_memory memory;
    const mz::test::test_mesh mesh = mz::test::torus(20, 10);
    const plane by{{0.0F, 1.0F, 0.0F}, 0.1F};
    // Todo lo del almacén se pide al crearlo, y eso pasa al iniciar el juego.
    mz::test::slicing_memory permanent;
    mz::slicing::piece_store store{permanent.m_out, std::uint32_t{64} << 10U, 8};

    const std::size_t before = allocations;
    const auto cut = mz::slicing::cut_mesh(mesh.view(), by, memory.m_out, memory.m_scratch);
    ASSERT_TRUE(cut.has_value());
    for (const mz::slicing::piece &one : cut.value().m_pieces) {
        store.destroy(store.create(cut.value(), one));
    }
    const std::size_t after = allocations;

    EXPECT_FALSE(cut.value().m_pieces.empty());
    EXPECT_EQ(after, before);
}

} // namespace
