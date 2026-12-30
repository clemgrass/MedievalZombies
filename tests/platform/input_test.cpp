// El input que entrega platform: la hora de cada evento, las teclas por posición, los botones
// y el movimiento del mouse.

#include "offscreen_test.h"

#include "mz/platform/context.h"
#include "mz/platform/event.h"
#include "mz/platform/key.h"
#include "mz/platform/window.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pen.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_touch.h>
#include <SDL3/SDL_video.h>
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace {

using mz::platform::context;
using mz::platform::event;
using mz::platform::event_type;
using mz::platform::key;
using mz::platform::key_count;
using mz::platform::mouse_button;
using mz::platform::window;

class TimestampTest : public OffscreenTest {};
class KeyTest : public OffscreenTest {};
class KeyLabelTest : public OffscreenTest {};
class MouseButtonTest : public OffscreenTest {};
class RawMouseTest : public OffscreenTest {};

SDL_Event key_press(SDL_Scancode scancode, SDL_Keycode letter = SDLK_UNKNOWN) {
    SDL_Event sdl_event{};
    sdl_event.key.type = SDL_EVENT_KEY_DOWN;
    sdl_event.key.scancode = scancode;
    sdl_event.key.key = letter;
    sdl_event.key.down = true;
    return sdl_event;
}

SDL_Event button_event(SDL_EventType type, std::uint8_t button) {
    SDL_Event sdl_event{};
    sdl_event.button.type = type;
    sdl_event.button.button = button;
    sdl_event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    return sdl_event;
}

// --- La hora de los eventos ---

// SDL_PushEvent les pone la hora de su reloj a los eventos que no traen una.
TEST_F(TimestampTest, IsOnTheSameClockAsNow) {
    context platform = started();
    const std::uint64_t before = platform.now_ns();
    push(key_press(SDL_SCANCODE_W));
    const std::uint64_t after = platform.now_ns();
    const event received = next(platform);
    EXPECT_GE(received.m_timestamp_ns, before);
    EXPECT_LE(received.m_timestamp_ns, after);
}

// La hora en que pasó, no la de la lectura.
TEST_F(TimestampTest, IsTheOneTheSystemGave) {
    context platform = started();
    SDL_Event first = key_press(SDL_SCANCODE_W);
    first.common.timestamp = 1'000;
    SDL_Event second = button_event(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT);
    second.common.timestamp = 2'000;
    SDL_Event third{};
    third.type = SDL_EVENT_QUIT;
    third.common.timestamp = 3'000;
    push(first);
    push(second);
    push(third);
    EXPECT_EQ(next(platform).m_timestamp_ns, 1'000U);
    EXPECT_EQ(next(platform).m_timestamp_ns, 2'000U);
    EXPECT_EQ(next(platform).m_timestamp_ns, 3'000U);
}

// --- Las teclas ---

// En un teclado francés, la tecla de la W manda la letra Z: el scancode es el mismo, y el
// keycode no.
TEST_F(KeyTest, TheSamePositionIsTheSameKeyInAnyLayout) {
    context platform = started();
    push(key_press(SDL_SCANCODE_W, SDLK_W));
    push(key_press(SDL_SCANCODE_W, SDLK_Z));
    EXPECT_EQ(next(platform).m_key, key::w);
    EXPECT_EQ(next(platform).m_key, key::w);
}

TEST_F(KeyTest, EachPositionArrivesWithItsOwnName) {
    constexpr std::array<std::pair<SDL_Scancode, key>, 12> expected{{
        {SDL_SCANCODE_A, key::a},
        {SDL_SCANCODE_Z, key::z},
        {SDL_SCANCODE_1, key::digit_1},
        {SDL_SCANCODE_0, key::digit_0},
        {SDL_SCANCODE_RETURN, key::enter},
        {SDL_SCANCODE_SPACE, key::space},
        {SDL_SCANCODE_NONUSBACKSLASH, key::iso_extra},
        {SDL_SCANCODE_F12, key::f12},
        {SDL_SCANCODE_UP, key::arrow_up},
        {SDL_SCANCODE_KP_0, key::keypad_0},
        {SDL_SCANCODE_LSHIFT, key::left_shift},
        {SDL_SCANCODE_RGUI, key::right_super},
    }};
    context platform = started();
    for (const auto &[scancode, name] : expected) {
        EXPECT_EQ(arrival(platform, key_press(scancode)).m_key, name) << "scancode " << scancode;
    }
}

// Recorre todos los scancodes: cada tecla con nombre sale de uno solo, y ninguna queda sin el
// suyo.
TEST_F(KeyTest, EveryNamedKeyComesFromExactlyOnePosition) {
    context platform = started();
    std::set<key> seen;
    for (int scancode = 0; scancode < SDL_SCANCODE_COUNT; ++scancode) {
        const key received =
            arrival(platform, key_press(static_cast<SDL_Scancode>(scancode))).m_key;
        if (received != key::unknown) {
            EXPECT_TRUE(seen.insert(received).second) << "scancode " << scancode;
        }
    }
    EXPECT_EQ(seen.size(), key_count - 1);
}

// Sin un escritorio, SDL usa la distribución de Estados Unidos. Con otra, se prueba a mano.
TEST_F(KeyLabelTest, IsWhatTheKeyWrites) {
    const context platform = started();
    EXPECT_EQ(platform.key_label(key::w), "W");
    EXPECT_EQ(platform.key_label(key::digit_1), "1");
    EXPECT_EQ(platform.key_label(key::semicolon), ";");
}

TEST_F(KeyLabelTest, IsEmptyForAKeyThatWritesNoSymbol) {
    const context platform = started();
    for (const key silent :
         {key::unknown, key::enter, key::escape, key::backspace, key::tab, key::space,
          key::delete_forward, key::f1, key::arrow_up, key::keypad_1, key::left_shift}) {
        EXPECT_EQ(platform.key_label(silent), "") << mz::platform::key_name(silent);
    }
}

// --- Los botones del mouse ---

TEST_F(MouseButtonTest, ArrivesDownAndUp) {
    context platform = started();
    push(button_event(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT));
    push(button_event(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT));
    const event down = next(platform);
    const event up = next(platform);
    EXPECT_EQ(down.m_type, event_type::mouse_button_down);
    EXPECT_EQ(down.m_button, mouse_button::right);
    EXPECT_EQ(up.m_type, event_type::mouse_button_up);
    EXPECT_EQ(up.m_button, mouse_button::right);
}

TEST_F(MouseButtonTest, EachButtonArrivesWithItsOwnName) {
    constexpr std::array<std::pair<std::uint8_t, mouse_button>, 6> expected{{
        {SDL_BUTTON_LEFT, mouse_button::left},
        {SDL_BUTTON_RIGHT, mouse_button::right},
        {SDL_BUTTON_MIDDLE, mouse_button::middle},
        {SDL_BUTTON_X1, mouse_button::back},
        {SDL_BUTTON_X2, mouse_button::forward},
        {SDL_BUTTON_X2 + 1, mouse_button::unknown},
    }};
    context platform = started();
    for (const auto &[button, name] : expected) {
        EXPECT_EQ(arrival(platform, button_event(SDL_EVENT_MOUSE_BUTTON_DOWN, button)).m_button,
                  name)
            << "botón " << int{button};
    }
}

// --- El movimiento del mouse ---

// La única ventana abierta, vista desde SDL.
SDL_Window *only_window() {
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    SDL_Window *found = count == 1 ? windows[0] : nullptr;
    SDL_free(static_cast<void *>(windows));
    return found;
}

SDL_Event moved_by(float x, float y, SDL_MouseID which = 1) {
    SDL_Event sdl_event{};
    sdl_event.motion.type = SDL_EVENT_MOUSE_MOTION;
    sdl_event.motion.windowID = SDL_GetWindowID(only_window());
    sdl_event.motion.which = which;
    sdl_event.motion.xrel = x;
    sdl_event.motion.yrel = y;
    return sdl_event;
}

SDL_Event focus_event(SDL_EventType type) {
    SDL_Event sdl_event{};
    sdl_event.window.type = type;
    return sdl_event;
}

// Una ventana sin foco para SDL. El driver offscreen no sabe capturar el mouse: con la ventana
// enfocada, pedirlo falla. Sin el foco, SDL solo anota el pedido, y eso alcanza para probar la
// traducción. Lo que hace un compositor de verdad se prueba a mano.
window opened_without_focus(context &platform) {
    window created = opened(platform);
    SDL_HideWindow(only_window());
    return created;
}

// El foco, inyectado como si viniera del compositor.
void focus(context &platform) {
    ASSERT_EQ(arrival(platform, focus_event(SDL_EVENT_WINDOW_FOCUS_GAINED)).m_type,
              event_type::focus_gained);
}

// Una ventana lista para recibir el mouse crudo.
window capturing(context &platform) {
    window created = opened_without_focus(platform);
    if (!created.set_relative_mouse(true)) {
        give_up(mz::platform::last_error());
    }
    focus(platform);
    return created;
}

TEST_F(RawMouseTest, SaysWhenTheSystemCannotCaptureIt) {
    context platform = started();
    window target = opened(platform);
    EXPECT_FALSE(target.set_relative_mouse(true));
    EXPECT_FALSE(mz::platform::last_error().empty());
}

TEST_F(RawMouseTest, ArrivesInCounts) {
    context platform = started();
    const window target = capturing(platform);
    const event received = arrival(platform, moved_by(3.0F, -5.0F));
    EXPECT_EQ(received.m_type, event_type::mouse_moved);
    EXPECT_EQ(received.m_motion.m_x, 3);
    EXPECT_EQ(received.m_motion.m_y, -5);
}

// Con el cursor libre, SDL informa píxeles de pantalla con la aceleración del sistema.
TEST_F(RawMouseTest, DoesNotArriveWithAFreeCursor) {
    context platform = started();
    window target = opened_without_focus(platform);
    focus(platform);
    EXPECT_FALSE(deliver(platform, moved_by(3.0F, 5.0F)).has_value());

    ASSERT_TRUE(target.set_relative_mouse(true));
    EXPECT_TRUE(deliver(platform, moved_by(3.0F, 5.0F)).has_value());
    ASSERT_TRUE(target.set_relative_mouse(false));
    EXPECT_FALSE(deliver(platform, moved_by(3.0F, 5.0F)).has_value());
}

// Sin el foco, SDL suelta el mouse aunque la ventana lo siga pidiendo: lo que llega al pasar
// el cursor por encima vuelve a ser píxeles.
TEST_F(RawMouseTest, DoesNotArriveWithoutFocus) {
    context platform = started();
    window target = opened_without_focus(platform);
    ASSERT_TRUE(target.set_relative_mouse(true));
    EXPECT_FALSE(deliver(platform, moved_by(3.0F, 5.0F)).has_value());

    focus(platform);
    EXPECT_TRUE(deliver(platform, moved_by(3.0F, 5.0F)).has_value());
    EXPECT_EQ(arrival(platform, focus_event(SDL_EVENT_WINDOW_FOCUS_LOST)).m_type,
              event_type::focus_lost);
    EXPECT_FALSE(deliver(platform, moved_by(3.0F, 5.0F)).has_value());
}

// SDL también convierte el dedo en la pantalla táctil y el lápiz en movimientos del mouse, y
// esos saltan de un punto a otro.
TEST_F(RawMouseTest, IgnoresTouchAndPen) {
    context platform = started();
    const window target = capturing(platform);
    EXPECT_FALSE(deliver(platform, moved_by(300.0F, 0.0F, SDL_TOUCH_MOUSEID)).has_value());
    EXPECT_FALSE(deliver(platform, moved_by(300.0F, 0.0F, SDL_PEN_MOUSEID)).has_value());
}

// Diez movimientos de un cuarto de cuenta son dos cuentas y media: ni se pierden ni se
// inventan. Un cuarto se representa exacto en un float.
TEST_F(RawMouseTest, FractionsOfACountAddUp) {
    context platform = started();
    const window target = capturing(platform);
    std::int32_t total_x = 0;
    std::int32_t total_y = 0;
    for (int i = 0; i < 10; ++i) {
        push(moved_by(0.25F, -0.25F));
    }
    while (const std::optional<event> received = platform.poll_event()) {
        EXPECT_EQ(received->m_type, event_type::mouse_moved);
        total_x += received->m_motion.m_x;
        total_y += received->m_motion.m_y;
    }
    EXPECT_EQ(total_x, 2);
    EXPECT_EQ(total_y, -2);

    // La media cuenta que faltaba.
    EXPECT_EQ(arrival(platform, moved_by(0.5F, 0.0F)).m_motion.m_x, 1);
}

// Un movimiento en un solo eje también es un movimiento.
TEST_F(RawMouseTest, OneAxisIsEnough) {
    context platform = started();
    const window target = capturing(platform);
    const event received = arrival(platform, moved_by(0.0F, 4.0F));
    EXPECT_EQ(received.m_motion.m_x, 0);
    EXPECT_EQ(received.m_motion.m_y, 4);
}

// Quien juega puede tener estas variables puestas para otro juego.
TEST_F(RawMouseTest, TheEnvironmentCannotTurnAccelerationOn) {
    ASSERT_EQ(setenv("SDL_MOUSE_RELATIVE_SYSTEM_SCALE", "1", 1), 0);
    ASSERT_EQ(setenv("SDL_MOUSE_RELATIVE_SPEED_SCALE", "3.5", 1), 0);
    {
        const context platform = started();
        EXPECT_STREQ(SDL_GetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE), "0");
        EXPECT_STREQ(SDL_GetHint(SDL_HINT_MOUSE_RELATIVE_SPEED_SCALE), "1");
    }
    ASSERT_EQ(unsetenv("SDL_MOUSE_RELATIVE_SYSTEM_SCALE"), 0);
    ASSERT_EQ(unsetenv("SDL_MOUSE_RELATIVE_SPEED_SCALE"), 0);
}

// Al moverse, el context se lleva lo que recordaba: el foco y la fracción pendiente.
TEST_F(RawMouseTest, SurvivesMovingTheContext) {
    context original = started();
    std::optional<window> target{capturing(original)};
    EXPECT_FALSE(deliver(original, moved_by(0.5F, 0.0F)).has_value());

    context moved{std::move(original)};
    EXPECT_EQ(arrival(moved, moved_by(0.5F, 0.0F)).m_motion.m_x, 1);
    // Antes que `moved`, que ahora es quien cierra SDL.
    target.reset();
}

} // namespace
