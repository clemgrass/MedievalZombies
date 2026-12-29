// La cola de liberación, sin Vulkan: guarda números, y "liberar" es anotarlos.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/region.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/release_queue.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::region;
using mz::gpu::release_queue;

arena make_arena() {
    auto created = region::create("cola", 4096);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

// Los que se liberan cuando la GPU terminó hasta el frame `completed`.
std::vector<int> released(release_queue<int> &queue, std::uint64_t completed) {
    std::vector<int> values;
    queue.collect(completed, [&](int value) { values.push_back(value); });
    return values;
}

// El criterio del ticket: lo soltado en el frame N se libera recién al empezar el N + 2, cuando
// la GPU ya terminó el N.
TEST(ReleaseQueueTest, WaitsForTheFramesInFlight) {
    arena memory = make_arena();
    release_queue<int> queue{memory, 8, "prueba"};
    constexpr std::uint64_t released_in = 5;
    queue.retire(50, released_in);

    for (std::uint64_t starting = released_in; starting < released_in + mz::gpu::frames_in_flight;
         ++starting) {
        EXPECT_TRUE(released(queue, starting - mz::gpu::frames_in_flight).empty());
        EXPECT_EQ(queue.size(), 1U);
    }
    EXPECT_EQ(released(queue, released_in), std::vector<int>{50});
    EXPECT_TRUE(queue.empty());
}

TEST(ReleaseQueueTest, ReleasesOnlyTheFinishedFramesAndKeepsTheOrder) {
    arena memory = make_arena();
    release_queue<int> queue{memory, 8, "prueba"};
    queue.retire(10, 1);
    queue.retire(11, 1);
    queue.retire(20, 2);
    queue.retire(30, 3);

    EXPECT_EQ(released(queue, 1), (std::vector<int>{10, 11}));
    EXPECT_EQ(queue.size(), 2U);
    // Lo ya liberado no vuelve a salir.
    EXPECT_TRUE(released(queue, 1).empty());
    EXPECT_EQ(released(queue, 3), (std::vector<int>{20, 30}));
}

// Los lugares vuelven a usarse: por la cola pasan muchos más que su capacidad.
TEST(ReleaseQueueTest, ItsPlacesAreReused) {
    arena memory = make_arena();
    release_queue<int> queue{memory, 2, "prueba"};
    int total = 0;
    for (std::uint64_t frame = 1; frame <= 100; ++frame) {
        queue.collect(frame - 1, [&](int /*value*/) { ++total; });
        queue.retire(1, frame);
        queue.retire(2, frame);
    }
    EXPECT_EQ(total, 198);
    EXPECT_EQ(queue.capacity(), 2U);
}

TEST(ReleaseQueueDeathTest, AFullQueueAbortsWithItsName) {
    arena memory = make_arena();
    release_queue<int> queue{memory, 1, "pedazos por liberar"};
    queue.retire(1, 1);
    EXPECT_DEATH(queue.retire(2, 1), "\"pedazos por liberar\" lleno: capacidad 1");
}

// Con un frame anterior al último, collect() se detendría antes de llegar a él.
TEST(ReleaseQueueDeathTest, AnOlderFrameAborts) {
    arena memory = make_arena();
    release_queue<int> queue{memory, 4, "prueba"};
    queue.retire(1, 7);
    EXPECT_DEATH(queue.retire(2, 6), "frame 6 después del 7");
}

} // namespace
