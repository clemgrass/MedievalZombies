#include "input_events.h"

#include "mz/input/step_input.h"
#include "mz/input/triggers.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace {

using mz::input::button_state;
using mz::input::hold_trigger;
using mz::input::repeat_trigger;
using mz::input::toggle_trigger;

constexpr button_state untouched{};
constexpr button_state pressed{.m_presses = 1, .m_down = true};
constexpr button_state held{.m_down = true};
constexpr button_state released{.m_releases = 1};
// Un toque entero dentro del paso.
constexpr button_state tapped{.m_presses = 1, .m_releases = 1};
// Se soltó y se volvió a apretar dentro del paso.
constexpr button_state pressed_again{.m_presses = 1, .m_releases = 1, .m_down = true};

// --- mantener ---------------------------------------------------------------------------

TEST(HoldTriggerTest, PressesOnceAfterTheWholeTime) {
    hold_trigger hold;
    EXPECT_EQ(hold.step(pressed, 3), untouched);
    EXPECT_EQ(hold.step(held, 3), untouched);
    EXPECT_EQ(hold.step(held, 3), untouched);
    EXPECT_EQ(hold.step(held, 3), pressed);
    EXPECT_EQ(hold.step(held, 3), held);
    EXPECT_EQ(hold.step(released, 3), released);
    EXPECT_EQ(hold.step(untouched, 3), untouched);
}

TEST(HoldTriggerTest, ReleasingBeforeTheTimeDoesNothingAndStartsOver) {
    hold_trigger hold;
    static_cast<void>(hold.step(pressed, 2));
    static_cast<void>(hold.step(held, 2));
    EXPECT_EQ(hold.step(released, 2), untouched);
    EXPECT_EQ(hold.step(pressed, 2), untouched);
    EXPECT_EQ(hold.step(held, 2), untouched);
    EXPECT_EQ(hold.step(held, 2), pressed);
}

TEST(HoldTriggerTest, ReleasingAndPressingInsideOneStepStartsOver) {
    hold_trigger hold;
    static_cast<void>(hold.step(pressed, 2));
    static_cast<void>(hold.step(held, 2));
    EXPECT_EQ(hold.step(pressed_again, 2), untouched);
    EXPECT_EQ(hold.step(held, 2), untouched);
    EXPECT_EQ(hold.step(held, 2), pressed);
    // Ya cumplido, lo mismo cuenta como soltarlo.
    EXPECT_EQ(hold.step(pressed_again, 2), released);
}

TEST(HoldTriggerTest, ATapNeverCounts) {
    hold_trigger hold;
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(hold.step(tapped, 1), untouched);
    }
}

TEST(HoldTriggerTest, CancelledItDoesNotCountARelease) {
    hold_trigger hold;
    static_cast<void>(hold.step(pressed, 1));
    EXPECT_EQ(hold.step(held, 1), pressed);
    hold.cancel();
    EXPECT_EQ(hold.step(untouched, 1), untouched);
}

// --- alternar ---------------------------------------------------------------------------

TEST(ToggleTriggerTest, OnePressTurnsItOnAndTheNextTurnsItOff) {
    toggle_trigger toggle;
    EXPECT_EQ(toggle.step(pressed), pressed);
    EXPECT_EQ(toggle.step(released), held);
    EXPECT_EQ(toggle.step(untouched), held);
    EXPECT_EQ(toggle.step(pressed), released);
    EXPECT_EQ(toggle.step(released), untouched);
}

TEST(ToggleTriggerTest, SeveralPressesInOneStepAreSeveralChanges) {
    toggle_trigger toggle;
    EXPECT_EQ(toggle.step({.m_presses = 2, .m_releases = 2}), tapped);
    EXPECT_EQ(toggle.step({.m_presses = 3, .m_releases = 3}),
              (button_state{.m_presses = 2, .m_releases = 1, .m_down = true}));
    EXPECT_EQ(toggle.step({.m_presses = 2, .m_releases = 2}), pressed_again);
}

TEST(ToggleTriggerTest, CancelledItTurnsOffWithoutCountingARelease) {
    toggle_trigger toggle;
    static_cast<void>(toggle.step(pressed));
    toggle.cancel();
    EXPECT_EQ(toggle.step(untouched), untouched);
    EXPECT_EQ(toggle.step(pressed), pressed);
}

// --- presionar rápido -------------------------------------------------------------------

TEST(RepeatTriggerTest, HeldItPressesAgainEverySoManySteps) {
    repeat_trigger repeat;
    EXPECT_EQ(repeat.step(pressed, 3), pressed);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(repeat.step(held, 3), held);
        EXPECT_EQ(repeat.step(held, 3), held);
        EXPECT_EQ(repeat.step(held, 3), pressed_again);
    }
    EXPECT_EQ(repeat.step(released, 3), released);
    EXPECT_EQ(repeat.step(untouched, 3), untouched);
}

TEST(RepeatTriggerTest, PressingFastStillCountsEveryPress) {
    repeat_trigger repeat;
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(repeat.step(tapped, 3), tapped);
    }
}

TEST(RepeatTriggerTest, EveryPressRestartsTheCount) {
    repeat_trigger repeat;
    static_cast<void>(repeat.step(pressed, 2));
    static_cast<void>(repeat.step(held, 2));
    EXPECT_EQ(repeat.step(pressed_again, 2), pressed_again);
    EXPECT_EQ(repeat.step(held, 2), held);
    EXPECT_EQ(repeat.step(held, 2), pressed_again);
}

TEST(RepeatTriggerTest, CancelledItStartsTheCountOver) {
    repeat_trigger repeat;
    static_cast<void>(repeat.step(pressed, 2));
    static_cast<void>(repeat.step(held, 2));
    repeat.cancel();
    static_cast<void>(repeat.step(pressed, 2));
    EXPECT_EQ(repeat.step(held, 2), held);
}

// --- lo que cumplen los tres ------------------------------------------------------------

// Las presiones menos las sueltas son siempre lo que cambió el estado: así un sistema puede
// guiarse por los contadores o por el estado, y ver lo mismo.
class counters {
public:
    void check(const button_state &state) {
        const auto change = static_cast<std::int64_t>(state.m_presses) - state.m_releases;
        ASSERT_EQ(change, (state.m_down ? 1 : 0) - (m_was_down ? 1 : 0));
        m_was_down = state.m_down;
    }

private:
    bool m_was_down = false;
};

TEST(TriggersProperty, TheCountersAlwaysMatchTheState) {
    mz::test::property_rng rng;
    hold_trigger hold;
    toggle_trigger toggle;
    repeat_trigger repeat;
    counters of_hold;
    counters of_toggle;
    counters of_repeat;
    bool down = false;
    for (int i = 0; i < 10'000; ++i) {
        // Casi siempre no pasa nada, para que haya botones mantenidos.
        const std::uint32_t changes = rng.next_u32() % 4 == 0 ? rng.next_u32() % 4 : 0;
        button_state state;
        for (std::uint32_t change = 0; change < changes; ++change) {
            down = !down;
            ++(down ? state.m_presses : state.m_releases);
        }
        state.m_down = down;
        of_hold.check(hold.step(state, 5));
        of_toggle.check(toggle.step(state));
        of_repeat.check(repeat.step(state, 5));
        ASSERT_FALSE(HasFatalFailure()) << "en el paso " << i;
    }
}

TEST(TriggersDeathTest, ATimeOfZeroStepsAborts) {
    hold_trigger hold;
    repeat_trigger repeat;
    EXPECT_DEATH(static_cast<void>(hold.step({.m_down = true}, 0)), "0 pasos");
    EXPECT_DEATH(static_cast<void>(repeat.step({.m_down = true}, 0)), "al menos 1 paso");
}

} // namespace
