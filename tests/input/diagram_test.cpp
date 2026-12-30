// El ejemplo del diagrama del reparto del input (docs/input/diagramas/reparto.d2): sus números
// salen de aquí.

#include "input_events.h"

#include "mz/core/arena.h"
#include "mz/core/fixed_timestep.h"
#include "mz/input/action.h"
#include "mz/input/action_map.h"
#include "mz/input/controls.h"
#include "mz/input/pending_input.h"
#include "mz/input/step_input.h"
#include "mz/platform/key.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <format>
#include <string>

namespace {

using mz::core::fixed_timestep;
using mz::input::action;
using mz::input::action_map;
using mz::input::pending_input;
using mz::input::step_actions;
using mz::input::step_input;
using mz::platform::key;
using mz::test::ms;

std::string described(const step_input &step) {
    const mz::input::button_state &e = step[key::e];
    return std::format("E: presiones {}, sueltas {}, queda {}; mouse: {}", e.m_presses,
                       e.m_releases, e.m_down ? "apretada" : "suelta", step.m_motion_x);
}

std::string described(const step_actions &step) {
    const mz::input::button_state &aim = step[action::aim];
    return std::format("apuntar: presiones {}, sueltas {}, queda {}; guía: {:.2f}°", aim.m_presses,
                       aim.m_releases, aim.m_down ? "apretada" : "suelta", step.m_guide.m_x);
}

struct described_step {
    std::string m_input;
    std::string m_actions;
};

// Un paso entero: lo que le toca y sus acciones.
described_step take(pending_input &pending, action_map &actions, std::uint64_t step_end_ns) {
    const step_input &input = pending.take_step(step_end_ns);
    return {.m_input = described(input), .m_actions = described(actions.step(input))};
}

double in_ms(std::uint64_t ns) { return static_cast<double>(ns) / static_cast<double>(ms); }

TEST(InputDiagramTest, WritesTheDiagramExample) {
    mz::core::arena memory = mz::test::input_memory();
    pending_input pending{memory};
    action_map actions{mz::input::default_controls()};
    fixed_timestep clock{0};

    pending.receive(mz::test::key_down(key::e, 5 * ms), 40 * ms);
    pending.receive(mz::test::key_up(key::e, 20 * ms), 40 * ms);
    pending.receive(mz::test::moved(3, 0, 38 * ms), 40 * ms);
    ASSERT_EQ(clock.advance(40 * ms), 2U);
    const std::uint64_t first_end = clock.step_end_ns(1);
    const std::uint64_t second_end = clock.step_end_ns(0);
    const auto [first, first_actions] = take(pending, actions, first_end);
    const auto [second, second_actions] = take(pending, actions, second_end);

    // El frame siguiente, a los 55 ms, corre un paso más.
    ASSERT_EQ(clock.advance(55 * ms), 1U);
    const auto [next, next_actions] = take(pending, actions, clock.step_end_ns(0));

    const std::string example =
        std::format("# Generado por InputDiagramTest.WritesTheDiagramExample\n"
                    "# (tests/input/diagram_test.cpp). No se edita a mano.\n"
                    "example_event: \"un frame de 40 ms:\\nla E baja a los 5 ms y sube a los 20;\\n"
                    "el mouse se mueve 3 a los 38\" {{class: example}}\n"
                    "example_step_end: \"2 pasos, que terminan\\na los {:.2f} y a los {:.2f} ms\" "
                    "{{class: example}}\n"
                    "example_step_input: \"paso 1 — {}\\npaso 2 — {}\\nen el frame siguiente:\\n"
                    "paso 3 — {}\" {{class: example}}\n"
                    "example_step_actions: \"en el juego, la E apunta:\\npaso 1 — {}\\n"
                    "paso 2 — {}\\npaso 3 — {}\" {{class: example}}\n",
                    in_ms(first_end), in_ms(second_end), first, second, next, first_actions,
                    second_actions, next_actions);
    mz::test::expect_diagram_example("reparto.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
