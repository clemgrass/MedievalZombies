#include "key_sdl.h"

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mz::platform {
namespace {

struct key_entry {
    key m_key;
    SDL_Scancode m_scancode;
    std::string_view m_name;
};

// NOLINTBEGIN(modernize-use-designated-initializers): son tablas, y repetir el nombre de cada
// columna en cada fila tapa los datos.

// Una fila por tecla, en el orden de key: la posición en la tabla es el valor del enum.
constexpr std::array<key_entry, key_count> keys{{
    {key::unknown, SDL_SCANCODE_UNKNOWN, "desconocida"},
    {key::a, SDL_SCANCODE_A, "a"},
    {key::b, SDL_SCANCODE_B, "b"},
    {key::c, SDL_SCANCODE_C, "c"},
    {key::d, SDL_SCANCODE_D, "d"},
    {key::e, SDL_SCANCODE_E, "e"},
    {key::f, SDL_SCANCODE_F, "f"},
    {key::g, SDL_SCANCODE_G, "g"},
    {key::h, SDL_SCANCODE_H, "h"},
    {key::i, SDL_SCANCODE_I, "i"},
    {key::j, SDL_SCANCODE_J, "j"},
    {key::k, SDL_SCANCODE_K, "k"},
    {key::l, SDL_SCANCODE_L, "l"},
    {key::m, SDL_SCANCODE_M, "m"},
    {key::n, SDL_SCANCODE_N, "n"},
    {key::o, SDL_SCANCODE_O, "o"},
    {key::p, SDL_SCANCODE_P, "p"},
    {key::q, SDL_SCANCODE_Q, "q"},
    {key::r, SDL_SCANCODE_R, "r"},
    {key::s, SDL_SCANCODE_S, "s"},
    {key::t, SDL_SCANCODE_T, "t"},
    {key::u, SDL_SCANCODE_U, "u"},
    {key::v, SDL_SCANCODE_V, "v"},
    {key::w, SDL_SCANCODE_W, "w"},
    {key::x, SDL_SCANCODE_X, "x"},
    {key::y, SDL_SCANCODE_Y, "y"},
    {key::z, SDL_SCANCODE_Z, "z"},
    {key::digit_1, SDL_SCANCODE_1, "1"},
    {key::digit_2, SDL_SCANCODE_2, "2"},
    {key::digit_3, SDL_SCANCODE_3, "3"},
    {key::digit_4, SDL_SCANCODE_4, "4"},
    {key::digit_5, SDL_SCANCODE_5, "5"},
    {key::digit_6, SDL_SCANCODE_6, "6"},
    {key::digit_7, SDL_SCANCODE_7, "7"},
    {key::digit_8, SDL_SCANCODE_8, "8"},
    {key::digit_9, SDL_SCANCODE_9, "9"},
    {key::digit_0, SDL_SCANCODE_0, "0"},
    {key::enter, SDL_SCANCODE_RETURN, "enter"},
    {key::escape, SDL_SCANCODE_ESCAPE, "escape"},
    {key::backspace, SDL_SCANCODE_BACKSPACE, "retroceso"},
    {key::tab, SDL_SCANCODE_TAB, "tab"},
    {key::space, SDL_SCANCODE_SPACE, "espacio"},
    {key::minus, SDL_SCANCODE_MINUS, "menos"},
    {key::equals, SDL_SCANCODE_EQUALS, "igual"},
    {key::left_bracket, SDL_SCANCODE_LEFTBRACKET, "corchete_izquierdo"},
    {key::right_bracket, SDL_SCANCODE_RIGHTBRACKET, "corchete_derecho"},
    {key::backslash, SDL_SCANCODE_BACKSLASH, "barra_invertida"},
    {key::semicolon, SDL_SCANCODE_SEMICOLON, "punto_y_coma"},
    {key::apostrophe, SDL_SCANCODE_APOSTROPHE, "apostrofo"},
    {key::grave, SDL_SCANCODE_GRAVE, "acento_grave"},
    {key::comma, SDL_SCANCODE_COMMA, "coma"},
    {key::period, SDL_SCANCODE_PERIOD, "punto"},
    {key::slash, SDL_SCANCODE_SLASH, "barra"},
    {key::iso_extra, SDL_SCANCODE_NONUSBACKSLASH, "extra_iso"},
    {key::caps_lock, SDL_SCANCODE_CAPSLOCK, "bloq_mayus"},
    {key::f1, SDL_SCANCODE_F1, "f1"},
    {key::f2, SDL_SCANCODE_F2, "f2"},
    {key::f3, SDL_SCANCODE_F3, "f3"},
    {key::f4, SDL_SCANCODE_F4, "f4"},
    {key::f5, SDL_SCANCODE_F5, "f5"},
    {key::f6, SDL_SCANCODE_F6, "f6"},
    {key::f7, SDL_SCANCODE_F7, "f7"},
    {key::f8, SDL_SCANCODE_F8, "f8"},
    {key::f9, SDL_SCANCODE_F9, "f9"},
    {key::f10, SDL_SCANCODE_F10, "f10"},
    {key::f11, SDL_SCANCODE_F11, "f11"},
    {key::f12, SDL_SCANCODE_F12, "f12"},
    {key::print_screen, SDL_SCANCODE_PRINTSCREEN, "imprimir_pantalla"},
    {key::scroll_lock, SDL_SCANCODE_SCROLLLOCK, "bloq_despl"},
    {key::pause, SDL_SCANCODE_PAUSE, "pausa"},
    {key::insert, SDL_SCANCODE_INSERT, "insertar"},
    {key::home, SDL_SCANCODE_HOME, "inicio"},
    {key::page_up, SDL_SCANCODE_PAGEUP, "re_pag"},
    {key::delete_forward, SDL_SCANCODE_DELETE, "suprimir"},
    {key::end, SDL_SCANCODE_END, "fin"},
    {key::page_down, SDL_SCANCODE_PAGEDOWN, "av_pag"},
    {key::arrow_right, SDL_SCANCODE_RIGHT, "flecha_derecha"},
    {key::arrow_left, SDL_SCANCODE_LEFT, "flecha_izquierda"},
    {key::arrow_down, SDL_SCANCODE_DOWN, "flecha_abajo"},
    {key::arrow_up, SDL_SCANCODE_UP, "flecha_arriba"},
    {key::num_lock, SDL_SCANCODE_NUMLOCKCLEAR, "bloq_num"},
    {key::keypad_divide, SDL_SCANCODE_KP_DIVIDE, "num_dividir"},
    {key::keypad_multiply, SDL_SCANCODE_KP_MULTIPLY, "num_multiplicar"},
    {key::keypad_minus, SDL_SCANCODE_KP_MINUS, "num_menos"},
    {key::keypad_plus, SDL_SCANCODE_KP_PLUS, "num_mas"},
    {key::keypad_enter, SDL_SCANCODE_KP_ENTER, "num_enter"},
    {key::keypad_1, SDL_SCANCODE_KP_1, "num_1"},
    {key::keypad_2, SDL_SCANCODE_KP_2, "num_2"},
    {key::keypad_3, SDL_SCANCODE_KP_3, "num_3"},
    {key::keypad_4, SDL_SCANCODE_KP_4, "num_4"},
    {key::keypad_5, SDL_SCANCODE_KP_5, "num_5"},
    {key::keypad_6, SDL_SCANCODE_KP_6, "num_6"},
    {key::keypad_7, SDL_SCANCODE_KP_7, "num_7"},
    {key::keypad_8, SDL_SCANCODE_KP_8, "num_8"},
    {key::keypad_9, SDL_SCANCODE_KP_9, "num_9"},
    {key::keypad_0, SDL_SCANCODE_KP_0, "num_0"},
    {key::keypad_period, SDL_SCANCODE_KP_PERIOD, "num_punto"},
    {key::menu, SDL_SCANCODE_APPLICATION, "menu"},
    {key::left_ctrl, SDL_SCANCODE_LCTRL, "ctrl_izquierdo"},
    {key::left_shift, SDL_SCANCODE_LSHIFT, "shift_izquierdo"},
    {key::left_alt, SDL_SCANCODE_LALT, "alt_izquierdo"},
    {key::left_super, SDL_SCANCODE_LGUI, "super_izquierdo"},
    {key::right_ctrl, SDL_SCANCODE_RCTRL, "ctrl_derecho"},
    {key::right_shift, SDL_SCANCODE_RSHIFT, "shift_derecho"},
    {key::right_alt, SDL_SCANCODE_RALT, "alt_derecho"},
    {key::right_super, SDL_SCANCODE_RGUI, "super_derecho"},
}};

struct mouse_button_entry {
    mouse_button m_button;
    std::uint8_t m_sdl_button;
    std::string_view m_name;
};

// SDL cuenta los botones desde 1: el 0 no es ninguno.
constexpr std::array<mouse_button_entry, mouse_button_count> mouse_buttons{{
    {mouse_button::unknown, 0, "mouse_desconocido"},
    {mouse_button::left, SDL_BUTTON_LEFT, "mouse_izquierdo"},
    {mouse_button::right, SDL_BUTTON_RIGHT, "mouse_derecho"},
    {mouse_button::middle, SDL_BUTTON_MIDDLE, "mouse_medio"},
    {mouse_button::back, SDL_BUTTON_X1, "mouse_atras"},
    {mouse_button::forward, SDL_BUTTON_X2, "mouse_adelante"},
}};

// NOLINTEND(modernize-use-designated-initializers)

// Una fila fuera de lugar le daría a una tecla el nombre de otra: se revisa al compilar.
consteval bool rows_follow_the_enums() {
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (static_cast<std::size_t>(keys.at(i).m_key) != i) {
            return false;
        }
    }
    for (std::size_t i = 0; i < mouse_buttons.size(); ++i) {
        if (static_cast<std::size_t>(mouse_buttons.at(i).m_button) != i) {
            return false;
        }
    }
    return true;
}
static_assert(rows_follow_the_enums(), "las filas de las tablas siguen el orden de los enums");

} // namespace

std::string_view key_name(key which) { return keys[static_cast<std::size_t>(which)].m_name; }

std::string_view mouse_button_name(mouse_button which) {
    return mouse_buttons[static_cast<std::size_t>(which)].m_name;
}

namespace detail {

// Recorre la tabla: son 106 filas, y las teclas llegan de a pocas por frame.
key key_from(SDL_Scancode scancode) {
    for (const key_entry &entry : keys) {
        if (entry.m_scancode == scancode) {
            return entry.m_key;
        }
    }
    return key::unknown;
}

SDL_Scancode scancode_of(key which) { return keys[static_cast<std::size_t>(which)].m_scancode; }

mouse_button mouse_button_from(std::uint8_t sdl_button) {
    for (const mouse_button_entry &entry : mouse_buttons) {
        if (entry.m_sdl_button == sdl_button) {
            return entry.m_button;
        }
    }
    return mouse_button::unknown;
}

} // namespace detail

} // namespace mz::platform
