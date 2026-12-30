#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/game_loop.h"
#include "mz/core/region.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/core/world.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::game_loop;
using mz::core::previous_transform;
using mz::core::region;
using mz::core::simulation;
using mz::core::transform;

constexpr std::uint64_t ms = 1'000'000;
constexpr std::size_t kib = std::size_t{1} << 10U;

using test_world = mz::core::world<transform, previous_transform>;

region make_region(std::string_view name) {
    auto created = region::create(name, 16 * kib);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región \"{}\"", name);
    return std::move(created).value();
}

// Un loop con el reloj en 0 y una entidad que avanza 1 m por paso.
class GameLoopTest : public testing::Test {
protected:
    GameLoopTest() {
        m_world.table<transform>().add(m_moving, {});
        m_world.table<previous_transform>().add(m_moving, {});
    }

    // Lo que el render tuvo a mano. Se compara fuera del render: si no corriera, una comparación
    // ahí adentro no fallaría.
    struct seen {
        float m_alpha = -1.0F;
        float m_previous_x = -1.0F;
        float m_current_x = -1.0F;
    };
    seen run_and_look(std::uint64_t now_ns) {
        seen result;
        m_loop.run_frame(
            now_ns, simulation::running, m_world,
            [&](arena &, std::uint64_t) {
                m_world.table<transform>().get(m_moving)->m_position.m_x += 1.0F;
            },
            [&](arena &, float alpha) {
                result = {
                    .m_alpha = alpha,
                    .m_previous_x =
                        m_world.table<previous_transform>().get(m_moving)->m_value.m_position.m_x,
                    .m_current_x = m_world.table<transform>().get(m_moving)->m_position.m_x};
            });
        return result;
    }

    arena m_permanent{make_region("mundo")};
    test_world m_world{m_permanent, 8};
    entity m_moving = m_world.entities().create();
    game_loop m_loop{make_region("arena del paso"), make_region("arena del frame"), 0};
};

TEST_F(GameLoopTest, RendersOnceAfterEveryStepOfTheFrame) {
    std::vector<std::string_view> calls;
    m_loop.run_frame(
        50 * ms, simulation::running, m_world,
        [&](arena &, std::uint64_t) { calls.emplace_back("paso"); },
        [&](arena &, float) { calls.emplace_back("render"); });
    EXPECT_EQ(calls, (std::vector<std::string_view>{"paso", "paso", "paso", "render"}));
}

// Con ese final, la capa del input sabe qué eventos le tocan al paso.
TEST_F(GameLoopTest, EveryStepKnowsWhenItEnds) {
    std::vector<std::uint64_t> ends;
    const auto step = [&](arena &, std::uint64_t step_end_ns) { ends.push_back(step_end_ns); };
    const auto render = [](arena &, float) {};
    m_loop.run_frame(40 * ms, simulation::running, m_world, step, render);
    // 1/60 y 2/60 de segundo, redondeados hacia arriba al nanosegundo.
    EXPECT_EQ(ends, (std::vector<std::uint64_t>{16'666'667, 33'333'334}));
    m_loop.run_frame(50 * ms, simulation::running, m_world, step, render);
    EXPECT_EQ(ends.back(), 50 * ms);
}

TEST_F(GameLoopTest, TheRenderSeesTheLastTwoStepsAndTheAlpha) {
    const seen first = run_and_look(25 * ms);
    EXPECT_FLOAT_EQ(first.m_alpha, 0.5F);
    EXPECT_FLOAT_EQ(first.m_previous_x, 0.0F);
    EXPECT_FLOAT_EQ(first.m_current_x, 1.0F);
    // 2 pasos en este frame: el anterior es el del primero, no el del frame pasado.
    const seen second = run_and_look(50 * ms);
    EXPECT_FLOAT_EQ(second.m_alpha, 0.0F);
    EXPECT_FLOAT_EQ(second.m_previous_x, 2.0F);
    EXPECT_FLOAT_EQ(second.m_current_x, 3.0F);
}

// Si un frame sin pasos copiara igual, el anterior alcanzaría al actual y la imagen saltaría.
TEST_F(GameLoopTest, AFrameWithoutStepsKeepsThePreviousState) {
    EXPECT_FLOAT_EQ(run_and_look(20 * ms).m_current_x, 1.0F);
    const seen without_steps = run_and_look(25 * ms);
    EXPECT_FLOAT_EQ(without_steps.m_alpha, 0.5F);
    EXPECT_FLOAT_EQ(without_steps.m_previous_x, 0.0F);
    EXPECT_FLOAT_EQ(without_steps.m_current_x, 1.0F);
}

TEST_F(GameLoopTest, TheStepArenaIsEmptyAtTheStartOfEveryStep) {
    int steps = 0;
    m_loop.run_frame(
        50 * ms, simulation::running, m_world,
        [&](arena &step_memory, std::uint64_t) {
            EXPECT_EQ(step_memory.used(), 0U);
            static_cast<void>(step_memory.allocate(100, 1));
            ++steps;
        },
        [&](arena &, float) { EXPECT_EQ(m_loop.step_memory().used(), 0U); });
    EXPECT_EQ(steps, 3);
    // Con una arena por frame, el pico sería el de los 3 pasos juntos.
    EXPECT_EQ(m_loop.step_memory().peak(), 100U);
}

TEST_F(GameLoopTest, TheFrameArenaIsEmptyAtTheEndOfTheFrame) {
    for (std::uint64_t frame = 1; frame <= 3; ++frame) {
        m_loop.run_frame(
            frame * 16 * ms, simulation::running, m_world, [](arena &, std::uint64_t) {},
            [](arena &frame_memory, float) {
                EXPECT_EQ(frame_memory.used(), 0U);
                static_cast<void>(frame_memory.allocate(200, 1));
            });
        EXPECT_EQ(m_loop.frame_memory().used(), 0U);
    }
    EXPECT_EQ(m_loop.frame_memory().peak(), 200U);
}

TEST_F(GameLoopTest, DestroysTheMarkedEntitiesAtTheEndOfTheirStep) {
    std::vector<bool> alive;
    m_loop.run_frame(
        34 * ms, simulation::running, m_world,
        [&](arena &, std::uint64_t) {
            const bool lives = m_world.entities().is_alive(m_moving);
            alive.push_back(lives);
            if (lives) {
                m_world.entities().destroy_later(m_moving);
            }
        },
        [](arena &, float) {});
    EXPECT_EQ(alive, (std::vector<bool>{true, false}));
}

TEST_F(GameLoopTest, HeldItRendersWithoutSteppingAndResumesWithoutAJump) {
    int steps = 0;
    int renders = 0;
    const auto step = [&](arena &, std::uint64_t) { ++steps; };
    const auto render = [&](arena &, float) { ++renders; };
    m_loop.run_frame(5'000 * ms, simulation::held, m_world, step, render);
    EXPECT_EQ(steps, 0);
    EXPECT_EQ(renders, 1);
    m_loop.run_frame(5'017 * ms, simulation::running, m_world, step, render);
    EXPECT_EQ(steps, 1);
}

} // namespace
