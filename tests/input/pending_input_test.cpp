#include "input_events.h"

#include "mz/core/arena.h"
#include "mz/input/pending_input.h"
#include "mz/input/step_input.h"
#include "mz/platform/event.h"
#include "mz/platform/key.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

using mz::input::button_state;
using mz::input::pending_input;
using mz::input::step_input;
using mz::platform::event;
using mz::platform::event_type;
using mz::platform::key;
using mz::platform::mouse_button;
using mz::test::button_down;
using mz::test::button_up;
using mz::test::key_down;
using mz::test::key_up;
using mz::test::moved;
using mz::test::ms;

constexpr button_state pressed{.m_presses = 1, .m_releases = 0, .m_down = true};
constexpr button_state released{.m_presses = 0, .m_releases = 1, .m_down = false};
constexpr button_state tapped{.m_presses = 1, .m_releases = 1, .m_down = false};
constexpr button_state held{.m_presses = 0, .m_releases = 0, .m_down = true};
constexpr button_state untouched{};

// Los pasos de estos tests duran 10 ms, para que las cuentas se lean de un vistazo.
class PendingInputTest : public testing::Test {
protected:
    mz::core::arena m_memory = mz::test::input_memory();
    pending_input m_pending{m_memory};
};

TEST_F(PendingInputTest, EachEventGoesToTheStepThatCoversIt) {
    m_pending.receive(moved(1, 10, 5 * ms), 40 * ms);
    m_pending.receive(moved(2, 20, 15 * ms), 40 * ms);
    m_pending.receive(moved(4, 40, 18 * ms), 40 * ms);
    m_pending.receive(moved(8, 80, 25 * ms), 40 * ms);

    EXPECT_EQ(m_pending.take_step(10 * ms).m_motion_x, 1);
    const step_input second = m_pending.take_step(20 * ms);
    EXPECT_EQ(second.m_motion_x, 6);
    EXPECT_EQ(second.m_motion_y, 60);
    EXPECT_EQ(m_pending.take_step(30 * ms).m_motion_x, 8);
    EXPECT_EQ(m_pending.take_step(40 * ms).m_motion_x, 0);
}

TEST_F(PendingInputTest, AnEventRightAtTheLimitBelongsToTheSecondStep) {
    m_pending.receive(moved(1, 0, 10 * ms - 1), 20 * ms);
    m_pending.receive(moved(2, 0, 10 * ms), 20 * ms);

    EXPECT_EQ(m_pending.take_step(10 * ms).m_motion_x, 1);
    EXPECT_EQ(m_pending.take_step(20 * ms).m_motion_x, 2);
}

TEST_F(PendingInputTest, WhatFallsAfterTheLastStepWaitsForTheNextFrame) {
    m_pending.receive(key_down(key::w, 13 * ms), 15 * ms);
    EXPECT_EQ(m_pending.take_step(10 * ms)[key::w], untouched);

    m_pending.receive(key_up(key::w, 24 * ms), 25 * ms);
    EXPECT_EQ(m_pending.take_step(20 * ms)[key::w], pressed);
    EXPECT_EQ(m_pending.take_step(30 * ms)[key::w], released);
}

TEST_F(PendingInputTest, AFutureTimestampCountsAsTheReadingTime) {
    m_pending.receive(key_down(key::e, std::numeric_limits<std::uint64_t>::max()), 15 * ms);

    EXPECT_EQ(m_pending.take_step(10 * ms)[key::e], untouched);
    EXPECT_EQ(m_pending.take_step(20 * ms)[key::e], pressed);
}

TEST_F(PendingInputTest, AnEventOfAStepThatAlreadyRanGoesToTheFirstOne) {
    static_cast<void>(m_pending.take_step(10 * ms));

    // El de la mitad trae una hora inválida. No arrastra a los otros dos.
    m_pending.receive(moved(1, 0, 25 * ms), 30 * ms);
    m_pending.receive(key_down(key::e, 0), 30 * ms);
    m_pending.receive(moved(2, 0, 26 * ms), 30 * ms);

    const step_input first = m_pending.take_step(20 * ms);
    EXPECT_EQ(first[key::e], pressed);
    EXPECT_EQ(first.m_motion_x, 0);
    EXPECT_EQ(m_pending.take_step(30 * ms).m_motion_x, 3);
}

// Entre dos frames de 60 FPS, un toque de 1 ms: el estado solo no lo vería.
TEST_F(PendingInputTest, AShortTapCountsOnePressAndOneRelease) {
    m_pending.receive(key_down(key::space, 4 * ms), 10 * ms);
    m_pending.receive(key_up(key::space, 5 * ms), 10 * ms);

    EXPECT_EQ(m_pending.take_step(10 * ms)[key::space], tapped);
    EXPECT_EQ(m_pending.take_step(20 * ms)[key::space], untouched);
}

TEST_F(PendingInputTest, AHeldButtonStaysDownWithoutCountingAgain) {
    m_pending.receive(button_down(mouse_button::left, 4 * ms), 10 * ms);
    EXPECT_EQ(m_pending.take_step(10 * ms)[mouse_button::left], pressed);
    EXPECT_EQ(m_pending.take_step(20 * ms)[mouse_button::left], held);

    m_pending.receive(button_up(mouse_button::left, 24 * ms), 30 * ms);
    EXPECT_EQ(m_pending.take_step(30 * ms)[mouse_button::left], released);
}

TEST_F(PendingInputTest, KeysAndMouseButtonsDoNotShareTheirState) {
    m_pending.receive(button_down(mouse_button::left, 4 * ms), 10 * ms);
    const step_input step = m_pending.take_step(10 * ms);

    EXPECT_EQ(step[mouse_button::left], pressed);
    EXPECT_EQ(std::ranges::count_if(step.m_buttons, &button_state::m_down), 1);
}

TEST_F(PendingInputTest, OnlyRealChangesCount) {
    event repeated = key_down(key::w, 3 * ms);
    repeated.m_repeat = true;

    // La ventana ganó el foco con la tecla apretada: la suelta llega sin su presión.
    m_pending.receive(key_up(key::q, 1 * ms), 10 * ms);
    m_pending.receive(key_down(key::w, 2 * ms), 10 * ms);
    m_pending.receive(repeated, 10 * ms);

    const step_input step = m_pending.take_step(10 * ms);
    EXPECT_EQ(step[key::q], untouched);
    EXPECT_EQ(step[key::w], pressed);
}

TEST_F(PendingInputTest, IgnoresWhatIsNotAKnownButtonOrMotion) {
    m_pending.receive(key_down(key::unknown, 1 * ms), 10 * ms);
    m_pending.receive(button_down(mouse_button::unknown, 2 * ms), 10 * ms);
    m_pending.receive(mz::test::make_event(event_type::focus_lost, 3 * ms), 10 * ms);

    EXPECT_EQ(m_pending.take_step(10 * ms), step_input{});
}

// La suelta trae una hora inválida. Antes que su presión, dejaría la tecla apretada para siempre.
TEST_F(PendingInputTest, AReleaseNeverGoesBeforeItsPress) {
    m_pending.receive(key_down(key::e, 15 * ms), 30 * ms);
    m_pending.receive(key_up(key::e, 0), 30 * ms);

    EXPECT_EQ(m_pending.take_step(10 * ms)[key::e], untouched);
    EXPECT_EQ(m_pending.take_step(20 * ms)[key::e], tapped);
    EXPECT_EQ(m_pending.take_step(30 * ms)[key::e], untouched);
}

// La cola, llena, y después 1 evento más.
TEST_F(PendingInputTest, WithOneEventTooManyTheMotionAddsUpTheSame) {
    for (std::size_t i = 0; i < pending_input::max_events + 1; ++i) {
        m_pending.receive(moved(3, -1, i), 10 * ms);
    }
    const step_input step = m_pending.take_step(10 * ms);
    EXPECT_EQ(step.m_motion_x, 3 * 2049);
    EXPECT_EQ(step.m_motion_y, -2049);
}

TEST_F(PendingInputTest, WithOneEventTooManyNoButtonIsLost) {
    for (std::size_t i = 0; i < pending_input::max_events; ++i) {
        m_pending.receive(moved(1, 0, i), 10 * ms);
    }
    m_pending.receive(key_down(key::space, 5 * ms), 10 * ms);

    const step_input step = m_pending.take_step(10 * ms);
    EXPECT_EQ(step[key::space], pressed);
    EXPECT_EQ(step.m_motion_x, 2048);
    // Pasó por la suma aparte, y sigue apretada.
    EXPECT_EQ(m_pending.take_step(20 * ms)[key::space], held);
}

TEST_F(PendingInputTest, EvenAFullQueueOfButtonsLosesNone) {
    for (std::size_t i = 0; i < pending_input::max_events + 1; ++i) {
        m_pending.receive(i % 2 == 0 ? key_down(key::e, i) : key_up(key::e, i), 10 * ms);
    }
    const button_state expected{.m_presses = 1025, .m_releases = 1024, .m_down = true};
    EXPECT_EQ(m_pending.take_step(10 * ms)[key::e], expected);
}

TEST_F(PendingInputTest, WhatDoesNotFitGoesAfterWhatWasAlreadyThere) {
    m_pending.receive(key_down(key::e, 12 * ms), 20 * ms);
    for (std::size_t i = 1; i < pending_input::max_events; ++i) {
        m_pending.receive(moved(1, 0, 5 * ms), 20 * ms);
    }
    // Su hora es del primer paso, pero la cola guarda algo del segundo.
    m_pending.receive(moved(100, 0, 6 * ms), 20 * ms);
    m_pending.receive(key_up(key::e, 13 * ms), 20 * ms);

    const step_input first = m_pending.take_step(10 * ms);
    EXPECT_EQ(first.m_motion_x, 2047);
    EXPECT_EQ(first[key::e], untouched);
    const step_input second = m_pending.take_step(20 * ms);
    EXPECT_EQ(second.m_motion_x, 100);
    EXPECT_EQ(second[key::e], tapped);
}

TEST_F(PendingInputTest, AfterFillingUpEachEventGoesToItsStepAgain) {
    for (std::size_t i = 0; i < pending_input::max_events + 1; ++i) {
        m_pending.receive(moved(1, 0, 5 * ms), 10 * ms);
    }
    EXPECT_EQ(m_pending.take_step(10 * ms).m_motion_x, 2049);

    m_pending.receive(moved(1, 0, 15 * ms), 30 * ms);
    m_pending.receive(moved(2, 0, 25 * ms), 30 * ms);
    EXPECT_EQ(m_pending.take_step(20 * ms).m_motion_x, 1);
    EXPECT_EQ(m_pending.take_step(30 * ms).m_motion_x, 2);
}

// Con horas al azar, muchas inválidas, y frames que a veces desbordan la cola: la suma de todos
// los pasos es la de todos los eventos.
TEST(PendingInputProperty, NothingIsLostOrCountedTwice) {
    mz::test::property_rng rng;
    mz::core::arena memory = mz::test::input_memory();
    pending_input pending{memory};
    constexpr std::array keys{key::w, key::e, key::space};

    step_input sent;
    step_input used;
    const auto use = [&used](const step_input &step) {
        used.m_motion_x += step.m_motion_x;
        used.m_motion_y += step.m_motion_y;
        for (std::size_t i = 0; i < used.m_buttons.size(); ++i) {
            used.m_buttons[i].m_presses += step.m_buttons[i].m_presses;
            used.m_buttons[i].m_releases += step.m_buttons[i].m_releases;
            used.m_buttons[i].m_down = step.m_buttons[i].m_down;
        }
    };

    std::uint64_t now = 0;
    std::uint64_t step_end = 0;
    for (int frame = 0; frame < 300; ++frame) {
        now += rng.next_u32() % (60 * ms);
        const std::uint32_t events = rng.next_u32() % (frame % 10 == 0 ? 5000 : 20);
        for (std::uint32_t i = 0; i < events; ++i) {
            const std::uint64_t at = rng.next_u32() % (now + 20 * ms);
            if (rng.next_u32() % 2 == 0) {
                const auto x = static_cast<std::int32_t>(rng.next_u32() % 200) - 100;
                pending.receive(moved(x, -x, at), now);
                sent.m_motion_x += x;
                sent.m_motion_y -= x;
            } else {
                const key which = keys[rng.next_u32() % keys.size()];
                button_state &state = sent.m_buttons[mz::input::button_index(which)];
                pending.receive(state.m_down ? key_up(which, at) : key_down(which, at), now);
                ++(state.m_down ? state.m_releases : state.m_presses);
                state.m_down = !state.m_down;
            }
        }
        for (; step_end + 10 * ms <= now; step_end += 10 * ms) {
            use(pending.take_step(step_end + 10 * ms));
        }
    }
    // Lo que esperaba al frame siguiente.
    use(pending.take_step(now + 1));
    EXPECT_EQ(used, sent);
}

} // namespace
