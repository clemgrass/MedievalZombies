// Un paso de la simulación no pide memoria al sistema: todo sale de lo que se reservó al iniciar.

#include "headless_game.h"

#include "mz/platform/key.h"
#include "mz/test/counting_new.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>

namespace {

using mz::platform::key;
using mz::test::allocations;
using mz::test::headless_game;
using mz::test::ms;
using mz::test::pressed;
using mz::test::released;

// Sin este, el de abajo pasaría aunque el contador no funcionara.
TEST(GameAllocationTest, TheCounterSeesAnAllocation) {
    const std::size_t before = allocations;
    // Por un puntero volátil: si no, el compilador puede quitar un new que nadie usa.
    int *volatile kept = std::make_unique<int>(1).release();
    const std::unique_ptr<int> owner{kept};
    EXPECT_EQ(allocations, before + 1);
}

TEST(GameAllocationTest, CuttingAndPuttingBackDoNotAllocate) {
    headless_game game{{pressed(key::c, 100 * ms), released(key::c, 110 * ms),
                        pressed(key::c, 500 * ms), released(key::c, 510 * ms),
                        pressed(key::c, 900 * ms)}};
    const std::size_t before = allocations;
    game.run_steps(120);
    const std::size_t after = allocations;

    EXPECT_EQ(game.pieces().size(), 4U);
    EXPECT_EQ(after, before);
}

} // namespace
