#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/event_queue.h"
#include "mz/core/plane.h"
#include "mz/core/region.h"
#include "mz/core/vec.h"
#include "mz/slicing/slice_request.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <utility>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::entity_registry;
using mz::core::event_queue;
using mz::core::plane;
using mz::core::region;
using mz::core::vec3;
using mz::slicing::max_slice_requests;
using mz::slicing::slice_request;

arena make_arena() {
    auto created = region::create("arena del paso", std::size_t{16} << 10U);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

TEST(SliceRequestTest, TheQueueCarriesWhoAndWhere) {
    arena memory = make_arena();
    entity_registry entities{memory, 4};
    const entity first = entities.create();
    const entity second = entities.create();

    event_queue<slice_request> requests{memory, max_slice_requests};
    requests.emit({.m_target = second, .m_plane = plane{vec3{0.0F, 1.0F, 0.0F}, 1.25F}});
    requests.emit({.m_target = first, .m_plane = plane{vec3{1.0F, 0.0F, 0.0F}, -0.5F}});

    const std::span<const slice_request> read = requests.read();
    ASSERT_EQ(read.size(), 2U);
    EXPECT_EQ(read[0].m_target, second);
    EXPECT_FLOAT_EQ(read[0].m_plane.normal().m_y, 1.0F);
    EXPECT_FLOAT_EQ(read[0].m_plane.distance(), 1.25F);
    EXPECT_EQ(read[1].m_target, first);
    EXPECT_FLOAT_EQ(read[1].m_plane.distance(), -0.5F);
}

// 4 cortes por paso × 5 pasos de pausa de impacto.
TEST(SliceRequestTest, TheQueueHoldsTheWholeLimit) {
    arena memory = make_arena();
    entity_registry entities{memory, 1};
    const entity target = entities.create();
    event_queue<slice_request> requests{memory, max_slice_requests};
    std::size_t emitted = 0;
    while (!requests.full()) {
        requests.emit({.m_target = target, .m_plane = plane{vec3{0.0F, 1.0F, 0.0F}, 1.0F}});
        ++emitted;
    }
    EXPECT_EQ(emitted, 20U);
}

} // namespace
