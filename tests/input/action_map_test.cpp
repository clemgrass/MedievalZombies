#include "input_events.h"

#include "mz/core/arena.h"
#include "mz/core/game_loop.h"
#include "mz/core/region.h"
#include "mz/core/transform.h"
#include "mz/core/world.h"
#include "mz/input/action.h"
#include "mz/input/action_map.h"
#include "mz/input/controls.h"
#include "mz/input/pending_input.h"
#include "mz/input/step_input.h"
#include "mz/platform/key.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::input::action;
using mz::input::action_map;
using mz::input::button_index;
using mz::input::button_state;
using mz::input::default_controls;
using mz::input::input_context;
using mz::input::player_options;
using mz::input::step_actions;
using mz::input::step_input;
using mz::platform::key;
using mz::platform::mouse_button;
using mz::test::ms;

constexpr button_state untouched{};
constexpr button_state pressed{.m_presses = 1, .m_down = true};
constexpr button_state held{.m_down = true};
constexpr button_state released{.m_releases = 1};
constexpr button_state pressed_again{.m_presses = 1, .m_releases = 1, .m_down = true};

// Un teclado y un mouse a mano: cada paso recibe lo que se les hizo desde el anterior.
class hands {
public:
    template <typename Button> hands &press(Button which) {
        button_state &state = m_input.m_buttons[button_index(which)];
        ++state.m_presses;
        state.m_down = true;
        return *this;
    }
    template <typename Button> hands &release(Button which) {
        button_state &state = m_input.m_buttons[button_index(which)];
        ++state.m_releases;
        state.m_down = false;
        return *this;
    }
    hands &move_mouse(std::int64_t x, std::int64_t y) {
        m_input.m_motion_x += x;
        m_input.m_motion_y += y;
        return *this;
    }

    // El paso, y deja las manos listas para el siguiente.
    const step_actions &step(action_map &map) {
        const step_actions &actions = map.step(m_input);
        for (button_state &state : m_input.m_buttons) {
            state = {.m_down = state.m_down};
        }
        m_input.m_motion_x = 0;
        m_input.m_motion_y = 0;
        return actions;
    }

private:
    step_input m_input;
};

class ActionMapTest : public testing::Test {
protected:
    const step_actions &step() { return m_hands.step(m_map); }

    action_map m_map{default_controls()};
    hands m_hands;
};

// --- los controles ----------------------------------------------------------------------

// La tabla "Controles" de docs/vision/README.md, y las teclas fijas de los menús.
TEST_F(ActionMapTest, TheDefaultControlsAreTheOnesInTheVision) {
    const auto expect_from = [this](action which, auto button) {
        SCOPED_TRACE(static_cast<int>(which));
        m_hands.press(button);
        EXPECT_EQ(step()[which], pressed);
        m_hands.release(button);
        EXPECT_EQ(step()[which], released);
    };
    expect_from(action::aim, mouse_button::right);
    expect_from(action::aim, key::e);
    expect_from(action::attack, mouse_button::left);
    expect_from(action::attack, key::space);
    expect_from(action::dodge, key::q);
    expect_from(action::jog, key::left_shift);
    expect_from(action::interact, key::f);
    expect_from(action::pause, key::escape);
    expect_from(action::test_cut, key::c);

    m_map.open(input_context::menu);
    expect_from(action::menu_up, key::arrow_up);
    expect_from(action::menu_up, key::w);
    expect_from(action::menu_down, key::arrow_down);
    expect_from(action::menu_down, key::s);
    expect_from(action::menu_left, key::arrow_left);
    expect_from(action::menu_left, key::a);
    expect_from(action::menu_right, key::arrow_right);
    expect_from(action::menu_right, key::d);
    expect_from(action::menu_accept, key::enter);
    expect_from(action::menu_accept, key::space);
    expect_from(action::menu_back, key::escape);
}

TEST_F(ActionMapTest, AnotherTableChangesTheControls) {
    mz::input::controls changed = default_controls();
    changed[action::dodge] = mz::input::bind(key::x, mouse_button::back);
    action_map map{changed};
    m_hands.press(key::q);
    EXPECT_EQ(m_hands.step(map)[action::dodge], untouched);
    m_hands.press(mouse_button::back);
    EXPECT_EQ(m_hands.step(map)[action::dodge], pressed);
}

// --- dos entradas para una acción -------------------------------------------------------

TEST_F(ActionMapTest, TheSecondInputDoesNotPressWhatIsAlreadyDown) {
    m_hands.press(mouse_button::right);
    EXPECT_EQ(step()[action::aim], pressed);
    m_hands.press(key::e);
    EXPECT_EQ(step()[action::aim], held);
    m_hands.release(mouse_button::right);
    EXPECT_EQ(step()[action::aim], held);
    m_hands.release(key::e);
    EXPECT_EQ(step()[action::aim], released);
}

TEST_F(ActionMapTest, BothInputsInTheSameStepAreOnePress) {
    m_hands.press(mouse_button::right).press(key::e);
    EXPECT_EQ(step()[action::aim], pressed);
    m_hands.release(mouse_button::right).release(key::e);
    EXPECT_EQ(step()[action::aim], released);
}

TEST_F(ActionMapTest, ChangingFromOneInputToTheOtherKeepsItDown) {
    m_hands.press(mouse_button::right);
    static_cast<void>(step());
    m_hands.release(mouse_button::right).press(key::e);
    EXPECT_EQ(step()[action::aim], pressed_again);
}

TEST_F(ActionMapTest, TwoInputsBehaveLikeOneButtonHoweverTheyAreMixed) {
    mz::test::property_rng rng;
    bool e_down = false;
    bool mouse_down = false;
    bool was_down = false;
    for (int i = 0; i < 10'000; ++i) {
        for (std::uint32_t change = rng.next_u32() % 5; change > 0; --change) {
            if (rng.next_u32() % 2 == 0) {
                e_down ? m_hands.release(key::e) : m_hands.press(key::e);
                e_down = !e_down;
            } else {
                mouse_down ? m_hands.release(mouse_button::right)
                           : m_hands.press(mouse_button::right);
                mouse_down = !mouse_down;
            }
        }
        const button_state aim = step()[action::aim];
        ASSERT_EQ(aim.m_down, e_down || mouse_down) << "en el paso " << i;
        ASSERT_EQ(static_cast<std::int64_t>(aim.m_presses) - aim.m_releases,
                  (aim.m_down ? 1 : 0) - (was_down ? 1 : 0))
            << "en el paso " << i;
        was_down = aim.m_down;
    }
}

// --- moverse y guiar --------------------------------------------------------------------

TEST_F(ActionMapTest, MovesWithFourKeysAndNeverFasterInDiagonal) {
    const auto expect_move = [this](std::initializer_list<key> keys, float x, float y) {
        for (const key each : keys) {
            m_hands.press(each);
        }
        const step_actions &actions = step();
        EXPECT_FLOAT_EQ(actions.m_move.m_x, x);
        EXPECT_FLOAT_EQ(actions.m_move.m_y, y);
        for (const key each : keys) {
            m_hands.release(each);
        }
        static_cast<void>(step());
    };
    expect_move({key::w}, 0.0F, 1.0F);
    expect_move({key::s}, 0.0F, -1.0F);
    expect_move({key::a}, -1.0F, 0.0F);
    expect_move({key::d}, 1.0F, 0.0F);
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2.0F;
    expect_move({key::w, key::d}, diagonal, diagonal);
    expect_move({key::w, key::s}, 0.0F, 0.0F);
    expect_move({key::w, key::s, key::a}, -1.0F, 0.0F);
}

TEST_F(ActionMapTest, ATapInsideTheStepStillMoves) {
    m_hands.press(key::w).release(key::w);
    EXPECT_FLOAT_EQ(step().m_move.m_y, 1.0F);
    EXPECT_FLOAT_EQ(step().m_move.m_y, 0.0F);
}

TEST_F(ActionMapTest, TheMouseGuidesInDegrees) {
    m_hands.move_mouse(100, -40);
    const step_actions &actions = step();
    EXPECT_FLOAT_EQ(actions.m_guide.m_x, 5.0F);
    EXPECT_FLOAT_EQ(actions.m_guide.m_y, -2.0F);
    EXPECT_FLOAT_EQ(step().m_guide.m_x, 0.0F);
}

TEST_F(ActionMapTest, TheSensitivityAndTheInversionAreAppliedBeforeTheStep) {
    action_map map{default_controls(),
                   {.m_mouse_sensitivity = 2.0F, .m_mouse_invert = {.m_y = true}}};
    m_hands.move_mouse(100, -40);
    const step_actions &actions = m_hands.step(map);
    EXPECT_FLOAT_EQ(actions.m_guide.m_x, 10.0F);
    EXPECT_FLOAT_EQ(actions.m_guide.m_y, 4.0F);
}

// --- los contextos ----------------------------------------------------------------------

TEST_F(ActionMapTest, TheContextOnTopCoversTheOnesBelow) {
    m_map.open(input_context::menu);
    m_hands.press(key::space).press(key::w).press(key::q).move_mouse(100, 100);
    const step_actions &in_menu = step();
    EXPECT_EQ(in_menu[action::menu_accept], pressed);
    EXPECT_EQ(in_menu[action::menu_up], pressed);
    EXPECT_EQ(in_menu[action::attack], untouched);
    EXPECT_EQ(in_menu[action::dodge], untouched);
    EXPECT_FLOAT_EQ(in_menu.m_move.m_y, 0.0F);
    EXPECT_FLOAT_EQ(in_menu.m_guide.m_x, 0.0F);

    m_hands.release(key::space).release(key::w).release(key::q);
    static_cast<void>(step());
    m_map.close(input_context::menu);
    m_hands.press(key::space);
    const step_actions &in_game = step();
    EXPECT_EQ(in_game[action::attack], pressed);
    EXPECT_EQ(in_game[action::menu_accept], untouched);
}

TEST_F(ActionMapTest, TheHighestOpenOneRulesNoMatterTheOrder) {
    EXPECT_EQ(m_map.active(), input_context::game);
    m_map.open(input_context::menu);
    m_map.open(input_context::cinematic);
    m_map.open_sequence({});
    EXPECT_EQ(m_map.active(), input_context::menu);
    m_map.close(input_context::menu);
    EXPECT_EQ(m_map.active(), input_context::cinematic);
    m_map.close(input_context::cinematic);
    EXPECT_EQ(m_map.active(), input_context::sequence);
    m_map.close(input_context::sequence);
    EXPECT_EQ(m_map.active(), input_context::game);
}

TEST_F(ActionMapTest, ASequenceListensOnlyToWhatItAllowsAndToPause) {
    m_map.open_sequence({.m_allowed = {action::attack}});
    m_hands.press(key::space).press(key::q).press(key::escape).press(key::w).move_mouse(100, 0);
    const step_actions &closed = step();
    EXPECT_EQ(closed[action::attack], pressed);
    EXPECT_EQ(closed[action::pause], pressed);
    EXPECT_EQ(closed[action::dodge], untouched);
    EXPECT_FLOAT_EQ(closed.m_move.m_y, 0.0F);
    EXPECT_FLOAT_EQ(closed.m_guide.m_x, 0.0F);

    m_map.open_sequence({.m_allowed = {action::attack}, .m_move = true, .m_guide = true});
    m_hands.move_mouse(100, 0);
    const step_actions &open = step();
    EXPECT_FLOAT_EQ(open.m_move.m_y, 1.0F);
    EXPECT_FLOAT_EQ(open.m_guide.m_x, 5.0F);
}

TEST_F(ActionMapTest, ACinematicOnlySkipsAndPauses) {
    m_map.open(input_context::cinematic);
    m_hands.press(key::enter).press(key::escape).press(key::q);
    const step_actions &first = step();
    EXPECT_EQ(first[action::pause], pressed);
    EXPECT_EQ(first[action::dodge], untouched);
    EXPECT_EQ(first[action::skip], untouched);
    // Saltar se mantiene 1 s: 60 pasos después del que lo apretó.
    for (int i = 0; i < 59; ++i) {
        ASSERT_EQ(step()[action::skip], untouched) << "después de " << i;
    }
    EXPECT_EQ(step()[action::skip], pressed);
    EXPECT_EQ(step()[action::skip], held);
}

// --- cancelar lo apretado ---------------------------------------------------------------

// Si contara una suelta, abrir la pausa en medio de una carga lanzaría el tajo.
TEST_F(ActionMapTest, OpeningAnotherContextCancelsWithoutARelease) {
    m_hands.press(mouse_button::left);
    EXPECT_EQ(step()[action::attack], pressed);
    m_map.open(input_context::menu);
    EXPECT_EQ(step()[action::attack], untouched);
    m_map.close(input_context::menu);
    EXPECT_EQ(step()[action::attack], untouched);
    m_hands.release(mouse_button::left);
    EXPECT_EQ(step()[action::attack], untouched);
    m_hands.press(mouse_button::left);
    EXPECT_EQ(step()[action::attack], pressed);
}

TEST_F(ActionMapTest, TheKeyThatOpenedTheMenuDoesNotCloseIt) {
    m_hands.press(key::escape);
    EXPECT_EQ(step()[action::pause], pressed);
    m_map.open(input_context::menu);
    EXPECT_EQ(step()[action::menu_back], untouched);
    m_hands.release(key::escape);
    EXPECT_EQ(step()[action::menu_back], untouched);
    m_hands.press(key::escape);
    EXPECT_EQ(step()[action::menu_back], pressed);
}

TEST_F(ActionMapTest, ReleasingAndPressingInOneStepCountsAgain) {
    m_hands.press(key::space);
    static_cast<void>(step());
    m_map.open(input_context::menu);
    m_hands.release(key::space).press(key::space);
    EXPECT_EQ(step()[action::menu_accept], pressed);
    m_hands.release(key::space);
    EXPECT_EQ(step()[action::menu_accept], released);
}

TEST_F(ActionMapTest, MovingContinuesWhenTheContextComesBack) {
    m_hands.press(key::w);
    static_cast<void>(step());
    m_map.open(input_context::menu);
    EXPECT_FLOAT_EQ(step().m_move.m_y, 0.0F);
    m_map.close(input_context::menu);
    EXPECT_FLOAT_EQ(step().m_move.m_y, 1.0F);
}

TEST_F(ActionMapTest, NothingIsCancelledIfTheActiveContextDoesNotChange) {
    const mz::input::sequence_rules rules{.m_allowed = {action::attack}};
    m_map.open_sequence(rules);
    m_hands.press(key::space);
    EXPECT_EQ(step()[action::attack], pressed);
    // Las mismas reglas otra vez, y cerrar algo que no estaba abierto.
    m_map.open_sequence(rules);
    m_map.close(input_context::menu);
    EXPECT_EQ(step()[action::attack], held);

    m_map.open(input_context::menu);
    m_hands.press(key::enter);
    EXPECT_EQ(step()[action::menu_accept], pressed);
    // Lo que cambia por debajo del menú no lo toca.
    m_map.open_sequence({.m_allowed = {action::dodge}});
    m_map.close(input_context::sequence);
    m_map.open(input_context::menu);
    EXPECT_EQ(step()[action::menu_accept], held);
}

TEST_F(ActionMapTest, OtherRulesAreAnotherContext) {
    const mz::input::sequence_rules rules{.m_allowed = {action::attack}};
    std::array changed{rules, rules, rules, rules};
    changed[0].m_allowed = {action::attack, action::dodge};
    changed[1].m_rapid = {action::attack};
    changed[2].m_move = true;
    changed[3].m_guide = true;
    for (const mz::input::sequence_rules &other : changed) {
        m_map.open_sequence(rules);
        m_hands.press(key::space);
        EXPECT_EQ(step()[action::attack], pressed);
        m_map.open_sequence(other);
        EXPECT_EQ(step()[action::attack], untouched);
        m_hands.release(key::space);
        static_cast<void>(step());
    }
}

// --- las opciones del jugador -----------------------------------------------------------

TEST_F(ActionMapTest, AimingAndJoggingCanBeToggled) {
    action_map map{default_controls(), {.m_toggle_aim = true, .m_toggle_jog = true}};
    m_hands.press(key::e).press(key::left_shift);
    const step_actions &on = m_hands.step(map);
    EXPECT_EQ(on[action::aim], pressed);
    EXPECT_EQ(on[action::jog], pressed);
    m_hands.release(key::e).release(key::left_shift);
    const step_actions &still_on = m_hands.step(map);
    EXPECT_EQ(still_on[action::aim], held);
    EXPECT_EQ(still_on[action::jog], held);
    // Otro contexto también los apaga, sin contar una suelta.
    map.open(input_context::menu);
    map.close(input_context::menu);
    const step_actions &off = m_hands.step(map);
    EXPECT_EQ(off[action::aim], untouched);
    EXPECT_EQ(off[action::jog], untouched);
}

// Cuántas veces ataca en 25 pasos con el espacio mantenido.
std::uint32_t presses_while_held(const player_options &options,
                                 const mz::input::sequence_rules &rules) {
    action_map map{default_controls(), options};
    map.open_sequence(rules);
    hands both;
    both.press(key::space);
    std::uint32_t presses = 0;
    for (int i = 0; i < 25; ++i) {
        presses += both.step(map)[action::attack].m_presses;
    }
    return presses;
}

TEST(ActionMapRapidTest, HoldingPressesAgainOnlyIfThePlayerAndTheSequenceAskForIt) {
    const player_options hold{.m_hold_to_repeat = true};
    const mz::input::sequence_rules rapid{.m_allowed = {action::attack},
                                          .m_rapid = {action::attack}};
    // La del principio, y una cada 8 pasos.
    EXPECT_EQ(presses_while_held(hold, rapid), 4U);
    EXPECT_EQ(presses_while_held({}, rapid), 1U);
    EXPECT_EQ(presses_while_held(hold, {.m_allowed = {action::attack}}), 1U);
}

// --- lo que no se puede -----------------------------------------------------------------

TEST(ActionMapDeathTest, TheGameIsAlwaysOpenAndASequenceNeedsItsRules) {
    action_map map{default_controls()};
    EXPECT_DEATH(map.close(input_context::game), "siempre está abierto");
    EXPECT_DEATH(map.open(input_context::game), "siempre está abierto");
    EXPECT_DEATH(map.open(input_context::sequence), "open_sequence");
}

// --- dentro del game loop ---------------------------------------------------------------

mz::core::region make_region() {
    auto created = mz::core::region::create("test", std::size_t{16} << 10U);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return std::move(created).value();
}

// El camino entero: eventos, el loop de verdad, el reparto y la capa.
class ActionMapInTheLoopTest : public testing::Test {
protected:
    // Corre un frame, y anota las presiones de `which` en cada paso.
    template <typename AfterStep>
    void frame(std::uint64_t now_ns, action which, AfterStep after_step) {
        m_loop.run_frame(
            now_ns, mz::core::simulation::running, m_world,
            [&](arena &, std::uint64_t step_end_ns) {
                const step_actions &actions = m_map.step(m_pending.take_step(step_end_ns));
                m_presses.push_back(actions[which].m_presses);
                after_step(actions);
            },
            [](arena &, float) {});
    }

    arena m_permanent{make_region()};
    mz::core::world<mz::core::transform, mz::core::previous_transform> m_world{m_permanent, 8};
    mz::core::game_loop m_loop{make_region(), make_region(), 0};
    arena m_input_memory = mz::test::input_memory();
    mz::input::pending_input m_pending{m_input_memory};
    action_map m_map{default_controls()};
    std::vector<std::uint32_t> m_presses;
};

TEST_F(ActionMapInTheLoopTest, TheTestCutReachesTheStepWhenItWasPressed) {
    // Un frame de 50 ms corre 3 pasos. A los 20 ms es el segundo.
    m_pending.receive(mz::test::key_down(key::c, 20 * ms), 50 * ms);
    m_pending.receive(mz::test::key_up(key::c, 45 * ms), 50 * ms);
    frame(50 * ms, action::test_cut, [](const step_actions &) {});
    EXPECT_EQ(m_presses, (std::vector<std::uint32_t>{0, 1, 0}));
}

TEST_F(ActionMapInTheLoopTest, AContextOpenedByAStepRulesFromTheNextOneInTheSameFrame) {
    m_pending.receive(mz::test::key_down(key::q, 5 * ms), 50 * ms);
    m_pending.receive(mz::test::key_up(key::q, 10 * ms), 50 * ms);
    m_pending.receive(mz::test::key_down(key::q, 25 * ms), 50 * ms);
    // El primer paso esquiva y abre una secuencia donde no se puede esquivar.
    frame(50 * ms, action::dodge, [this](const step_actions &actions) {
        if (actions[action::dodge].m_presses > 0) {
            m_map.open_sequence({});
        }
    });
    EXPECT_EQ(m_presses, (std::vector<std::uint32_t>{1, 0, 0}));
}

} // namespace
