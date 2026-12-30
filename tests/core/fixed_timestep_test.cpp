#include "mz/core/fixed_timestep.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace {

using mz::core::fixed_timestep;

constexpr std::uint64_t second = 1'000'000'000;
constexpr std::uint64_t ms = 1'000'000;
// El reloj no empieza en 0: el juego ya lleva un rato cargando cuando arranca el loop.
constexpr std::uint64_t start = 3 * second + 17;

// Cuántos pasos corren en 10 s con frames parejos. Cada instante sale de la cuenta entera, así
// que el último cae justo en los 10 s.
std::uint32_t steps_in_ten_seconds(std::uint64_t fps) {
    fixed_timestep clock{start};
    std::uint32_t steps = 0;
    for (std::uint64_t frame = 1; frame <= 10 * fps; ++frame) {
        steps += clock.advance(start + frame * second / fps);
    }
    return steps;
}

TEST(FixedTimestepTest, TenSecondsAreSixHundredStepsAtAnyFrameRate) {
    EXPECT_EQ(steps_in_ten_seconds(30), 600U);
    EXPECT_EQ(steps_in_ten_seconds(60), 600U);
    EXPECT_EQ(steps_in_ten_seconds(144), 600U);
}

// Un paso de 1/60 s no es un número entero de nanosegundos: redondeado, una hora no daría la
// cuenta exacta.
TEST(FixedTimestepTest, DoesNotDriftInAnHour) {
    fixed_timestep clock{start};
    std::uint64_t steps = 0;
    constexpr std::uint64_t frames = std::uint64_t{3600} * 30;
    for (std::uint64_t frame = 1; frame <= frames; ++frame) {
        steps += clock.advance(start + frame * second / 30);
    }
    EXPECT_EQ(steps, 3600U * 60U);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.0F);
}

TEST(FixedTimestepTest, StartsWithNothingAccumulated) {
    fixed_timestep clock{start};
    EXPECT_FLOAT_EQ(clock.alpha(), 0.0F);
    EXPECT_EQ(clock.advance(start), 0U);
}

TEST(FixedTimestepTest, KeepsWhatDoesNotFillAStepForTheNextFrame) {
    fixed_timestep clock{start};
    // 25 ms son un paso y medio.
    EXPECT_EQ(clock.advance(start + 25 * ms), 1U);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.5F);
    EXPECT_EQ(clock.advance(start + 50 * ms), 2U);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.0F);
}

TEST(FixedTimestepTest, RunsNoStepInAFrameShorterThanOne) {
    fixed_timestep clock{start};
    EXPECT_EQ(clock.advance(start + 5 * ms), 0U);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.3F);
}

TEST(FixedTimestepTest, ALongFrameRunsEightStepsAndDropsTheRest) {
    fixed_timestep clock{start};
    EXPECT_EQ(clock.advance(start + second), fixed_timestep::max_steps);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.0F);
    // El frame siguiente no hereda nada del tirón.
    EXPECT_EQ(clock.advance(start + second + 5 * ms), 0U);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.3F);
}

// Con 8 pasos y algo menos de uno de sobra, no hay atraso que cortar: el resto sigue.
TEST(FixedTimestepTest, EightStepsWithoutAWholeOneLeftKeepTheRemainder) {
    fixed_timestep clock{start};
    EXPECT_EQ(clock.advance(start + 140 * ms), 8U);
    EXPECT_NEAR(clock.alpha(), 0.4F, 1e-6F);
}

TEST(FixedTimestepTest, HoldingRunsNothingAndDoesNotAccumulate) {
    fixed_timestep clock{start};
    EXPECT_EQ(clock.advance(start + 5 * ms), 0U);
    clock.hold(start + 10 * second);
    // Quieta, la imagen no se mueve: el alfa es el de antes.
    EXPECT_FLOAT_EQ(clock.alpha(), 0.3F);
    // Al seguir, cuenta desde aquí y no desde que se detuvo.
    EXPECT_EQ(clock.advance(start + 10 * second + 5 * ms), 0U);
    EXPECT_FLOAT_EQ(clock.alpha(), 0.6F);
}

// El segundo 1 termina el paso 60, y el 2, el 120: los finales no dependen de los frames.
TEST(FixedTimestepTest, StepsEndAtTheSameInstantsAtAnyFrameRate) {
    for (const std::uint64_t fps : {30U, 60U, 144U}) {
        SCOPED_TRACE(fps);
        fixed_timestep clock{start};
        std::uint64_t step = 0;
        for (std::uint64_t frame = 1; frame <= 2 * fps; ++frame) {
            const std::uint32_t steps = clock.advance(start + frame * second / fps);
            for (std::uint32_t i = 0; i < steps; ++i) {
                ++step;
                // El primer nanosegundo entero que no es de este paso.
                const std::uint64_t end = start + (step * second + 59) / 60;
                ASSERT_EQ(clock.step_end_ns(steps - 1 - i), end) << "paso " << step;
            }
        }
        EXPECT_EQ(step, 120U);
    }
}

TEST(FixedTimestepTest, AfterAHitchTheStepsCoverTheLatestTime) {
    fixed_timestep clock{start};
    ASSERT_EQ(clock.advance(start + second), 8U);
    EXPECT_EQ(clock.step_end_ns(0), start + second);
    // 7 pasos antes: 116,67 ms, con el final redondeado hacia arriba.
    EXPECT_EQ(clock.step_end_ns(7), start + second - 7 * second / 60);
}

// Falta 1 ns para el paso, y ese alfa redondeado a float da 1.
TEST(FixedTimestepTest, AlphaStaysBelowOneRightBeforeAStep) {
    fixed_timestep clock{start};
    EXPECT_EQ(clock.advance(start + second / 60), 0U);
    EXPECT_LT(clock.alpha(), 1.0F);
    EXPECT_GT(clock.alpha(), 0.999F);
}

TEST(FixedTimestepProperty, AnyFrameKeepsTheLimits) {
    mz::test::property_rng rng;
    fixed_timestep clock{start};
    std::uint64_t now = start;
    for (int i = 0; i < 10'000; ++i) {
        // Casi siempre un frame normal, y de vez en cuando un tirón de hasta 4 s.
        const std::uint64_t longest = rng.next_u32() % 16 == 0 ? 4 * second : 20 * ms;
        now += rng.next_u32() % longest;
        EXPECT_LE(clock.advance(now), fixed_timestep::max_steps);
        EXPECT_GE(clock.alpha(), 0.0F);
        EXPECT_LT(clock.alpha(), 1.0F);
    }
}

#ifndef NDEBUG
TEST(FixedTimestepDeathTest, TheClockNeverGoesBack) {
    fixed_timestep clock{start};
    EXPECT_DEATH(static_cast<void>(clock.advance(start - 1)), "reloj");
}

TEST(FixedTimestepDeathTest, AFrameHasNoMoreThanEightSteps) {
    const fixed_timestep clock{start};
    EXPECT_DEATH(static_cast<void>(clock.step_end_ns(fixed_timestep::max_steps)), "8 pasos");
}
#endif

} // namespace
