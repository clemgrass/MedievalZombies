#pragma once

// Las teclas y los botones del mouse, con nombres propios: el resto del engine nunca ve un
// código de SDL.
//
// Una tecla se nombra por su posición en el teclado, no por la letra que da. key::w es la
// que está arriba de la S en cualquier teclado, también en uno francés, donde da una "z". Así
// WASD es siempre la misma forma bajo la mano. Los nombres de las posiciones son los de un
// teclado de Estados Unidos. La letra que ve quien juega la da context::key_label().

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mz::platform {

// Las 105 teclas de un teclado ISO. Las demás (F13 en adelante, las multimedia, las propias
// de los teclados japoneses) llegan como unknown.
enum class key : std::uint8_t {
    unknown,
    a,
    b,
    c,
    d,
    e,
    f,
    g,
    h,
    i,
    j,
    k,
    l,
    m,
    n,
    o,
    p,
    q,
    r,
    s,
    t,
    u,
    v,
    w,
    x,
    y,
    z,
    digit_1,
    digit_2,
    digit_3,
    digit_4,
    digit_5,
    digit_6,
    digit_7,
    digit_8,
    digit_9,
    digit_0,
    enter,
    escape,
    backspace,
    tab,
    space,
    minus,
    equals,
    left_bracket,
    right_bracket,
    backslash,
    semicolon,
    apostrophe,
    grave,
    comma,
    period,
    slash,
    // La que un teclado ISO tiene de más, entre el shift izquierdo y la Z: "<" en los
    // teclados en español.
    iso_extra,
    caps_lock,
    f1,
    f2,
    f3,
    f4,
    f5,
    f6,
    f7,
    f8,
    f9,
    f10,
    f11,
    f12,
    print_screen,
    scroll_lock,
    pause,
    insert,
    home,
    page_up,
    delete_forward,
    end,
    page_down,
    arrow_right,
    arrow_left,
    arrow_down,
    arrow_up,
    num_lock,
    keypad_divide,
    keypad_multiply,
    keypad_minus,
    keypad_plus,
    keypad_enter,
    keypad_1,
    keypad_2,
    keypad_3,
    keypad_4,
    keypad_5,
    keypad_6,
    keypad_7,
    keypad_8,
    keypad_9,
    keypad_0,
    keypad_period,
    menu,
    left_ctrl,
    left_shift,
    left_alt,
    left_super,
    right_ctrl,
    right_shift,
    right_alt,
    right_super,
};

// Cuántos valores tiene key, con unknown: el tamaño de un arreglo indexado por tecla.
inline constexpr std::size_t key_count = static_cast<std::size_t>(key::right_super) + 1;

enum class mouse_button : std::uint8_t {
    // Cualquier botón después del quinto.
    unknown,
    left,
    right,
    middle,
    // Los dos del costado.
    back,
    forward,
};

inline constexpr std::size_t mouse_button_count =
    static_cast<std::size_t>(mouse_button::forward) + 1;

// El nombre con que una tecla o un botón se guarda en un archivo: minúsculas, dígitos y
// guion bajo. Es igual en todos los sistemas, y no hay dos iguales, ni siquiera entre una
// tecla y un botón. Cambiar uno rompe los controles que alguien ya guardó.
[[nodiscard]] std::string_view key_name(key which);
[[nodiscard]] std::string_view mouse_button_name(mouse_button which);

} // namespace mz::platform
