// La prueba de que el mismo gesto da lo mismo a cualquier FPS: una traza de eventos, con la hora de
// cada uno, corre con varios horarios de frames, y cada paso tiene que recibir lo mismo en todos.
//
// La traza es la de los eventos y no la de las acciones de cada paso. Con las acciones ya
// repartidas, el test pasaría aunque el reparto estuviera mal.

#include "input_events.h"

#include "mz/core/arena.h"
#include "mz/core/fixed_timestep.h"
#include "mz/input/action.h"
#include "mz/input/action_map.h"
#include "mz/input/controls.h"
#include "mz/input/pending_input.h"
#include "mz/input/press_buffer.h"
#include "mz/input/step_input.h"
#include "mz/platform/event.h"
#include "mz/platform/key.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using mz::core::fixed_timestep;
using mz::input::action;
using mz::input::action_map;
using mz::input::input_context;
using mz::input::pending_input;
using mz::input::press_buffer;
using mz::input::step_actions;
using mz::input::step_input;
using mz::platform::event;
using mz::platform::key;
using mz::platform::mouse_button;
using mz::test::ms;
using mz::test::property_rng;

constexpr std::uint64_t second = 1'000 * ms;
// El reloj no empieza en 0, ni en un múltiplo de lo que dura un paso.
constexpr std::uint64_t start = 3 * second + 17;
constexpr std::uint64_t length = 10 * second;
constexpr std::size_t total_steps = 600;

// 10 s de un mouse de 1000 Hz, y mientras tanto toques de 1 a 120 ms en dos teclas y en un botón.
std::vector<event> make_trace(property_rng &rng) {
    std::vector<event> trace;
    for (std::uint64_t at = 0; at < length; at += ms) {
        const auto x = static_cast<std::int32_t>(rng.next_u32() % 41) - 20;
        const auto y = static_cast<std::int32_t>(rng.next_u32() % 41) - 20;
        // Cada 50 ms termina un paso: ese evento cae justo en el límite. Los demás, cerca de su
        // milisegundo.
        const std::uint64_t jitter = at % (50 * ms) == 0 ? 0 : rng.next_u32() % ms;
        trace.push_back(mz::test::moved(x, y, start + at + jitter));
    }
    const auto add_taps = [&](const auto &down, const auto &up) {
        std::uint64_t at = 0;
        while (true) {
            const std::uint64_t press = at + (1 + rng.next_u32() % 200) * ms;
            const std::uint64_t release = press + (1 + rng.next_u32() % 120) * ms;
            if (release >= length) {
                return;
            }
            trace.push_back(down(start + press));
            trace.push_back(up(start + release));
            at = release;
        }
    };
    add_taps([](std::uint64_t at) { return mz::test::key_down(key::space, at); },
             [](std::uint64_t at) { return mz::test::key_up(key::space, at); });
    add_taps([](std::uint64_t at) { return mz::test::button_down(mouse_button::left, at); },
             [](std::uint64_t at) { return mz::test::button_up(mouse_button::left, at); });
    add_taps([](std::uint64_t at) { return mz::test::key_down(key::w, at); },
             [](std::uint64_t at) { return mz::test::key_up(key::w, at); });
    std::ranges::stable_sort(trace, {}, &event::m_timestamp_ns);
    return trace;
}

// Lo que ve la simulación en un paso.
struct step_result {
    step_input m_input;
    step_actions m_actions;
    // Si atacó en este paso, con el margen de press_buffer.
    bool m_attacked = false;

    friend bool operator==(const step_result &, const step_result &) = default;
};

// Corre la traza con un frame en cada una de esas horas. Cada frame lee los eventos que ya pasaron,
// como los entregaría platform.
//
// Los contextos los cambia la simulación: atacar abre una secuencia que dura 20 pasos. Si las
// acciones de un frame se armaran todas al empezarlo, los pasos que siguen al ataque usarían el
// contexto viejo, y cuántos son depende de los FPS.
std::vector<step_result> run(std::span<const event> trace,
                             const std::vector<std::uint64_t> &frames) {
    mz::core::arena memory = mz::test::input_memory();
    pending_input pending{memory};
    fixed_timestep clock{start};
    action_map map{mz::input::default_controls(), {.m_hold_to_repeat = true}};
    const mz::input::sequence_rules sequence{.m_allowed = {action::attack},
                                             .m_rapid = {action::attack}};
    press_buffer attack;
    std::size_t sequence_ends_at = 0;
    std::vector<step_result> results;
    std::size_t next = 0;
    for (const std::uint64_t now : frames) {
        for (; next < trace.size() && trace[next].m_timestamp_ns <= now; ++next) {
            pending.receive(trace[next], now);
        }
        const std::uint32_t steps = clock.advance(now);
        for (std::uint32_t i = 0; i < steps; ++i) {
            const step_input &input = pending.take_step(clock.step_end_ns(steps - 1 - i));
            const step_actions &actions = map.step(input);
            attack.step(actions[action::attack].m_presses, press_buffer::default_window);
            if (results.size() == sequence_ends_at) {
                map.close(input_context::sequence);
            }
            // Solo puede atacar en uno de cada 7 pasos, y no durante la secuencia.
            const bool attacked =
                results.size() % 7 == 0 && attack.pending() && map.active() == input_context::game;
            if (attacked) {
                attack.consume();
                map.open_sequence(sequence);
                sequence_ends_at = results.size() + 20;
            }
            results.push_back({.m_input = input, .m_actions = actions, .m_attacked = attacked});
        }
    }
    return results;
}

std::vector<std::uint64_t> even_frames(std::uint64_t fps) {
    std::vector<std::uint64_t> frames;
    for (std::uint64_t frame = 1; frame <= length / second * fps; ++frame) {
        frames.push_back(start + frame * second / fps);
    }
    return frames;
}

// De 1 a 133 ms, que son 8 pasos. Con frames más largos, el loop descarta tiempo y los pasos ya no
// son los mismos.
std::vector<std::uint64_t> uneven_frames(property_rng &rng) {
    std::vector<std::uint64_t> frames;
    std::uint64_t at = 0;
    while (at < length) {
        at = std::min(at + ms + rng.next_u32() % (132 * ms), length);
        frames.push_back(start + at);
    }
    return frames;
}

void expect_same_steps(const std::vector<step_result> &results,
                       const std::vector<step_result> &expected) {
    ASSERT_EQ(results.size(), expected.size());
    for (std::size_t i = 0; i < results.size(); ++i) {
        ASSERT_TRUE(results[i] == expected[i])
            << "el paso " << i << " recibió otra cosa: el mouse se movió "
            << results[i].m_input.m_motion_x << " y no " << expected[i].m_input.m_motion_x;
    }
}

TEST(RawTraceProperty, EveryStepGetsTheSameAtAnyFrameRate) {
    property_rng rng;
    const std::vector<event> trace = make_trace(rng);
    const std::vector<step_result> expected = run(trace, even_frames(60));
    ASSERT_EQ(expected.size(), total_steps);
    // La traza ejercita lo que compara: el contexto cambia muchas veces, con pasos en que se mueve
    // y pasos en que no puede, y hay toques enteros dentro de un paso.
    const auto count = [&expected](auto condition) {
        return std::ranges::count_if(expected, condition);
    };
    EXPECT_GT(count([](const step_result &step) { return step.m_attacked; }), 10);
    EXPECT_GT(count([](const step_result &step) { return step.m_actions.m_move.m_y > 0; }), 20);
    EXPECT_GT(count([](const step_result &step) {
                  return step.m_input[key::w].m_down && step.m_actions.m_move.m_y <= 0;
              }),
              20);
    EXPECT_GT(count([](const step_result &step) {
                  const auto &space = step.m_input[key::space];
                  return space.m_presses > 0 && space.m_releases > 0;
              }),
              0);

    for (const std::uint64_t fps : {20U, 30U, 59U, 144U, 1000U}) {
        SCOPED_TRACE(fps);
        expect_same_steps(run(trace, even_frames(fps)), expected);
    }
    for (int i = 0; i < 20; ++i) {
        SCOPED_TRACE("frames irregulares");
        expect_same_steps(run(trace, uneven_frames(rng)), expected);
    }
}

} // namespace
