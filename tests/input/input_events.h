#pragma once

// Eventos armados a mano para los tests del input, la memoria de la cola y la comparación de lo que
// recibe un paso, que el engine no necesita.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/region.h"
#include "mz/core/vec.h"
#include "mz/input/action.h"
#include "mz/input/step_input.h"
#include "mz/platform/event.h"
#include "mz/platform/key.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

// En el namespace de los tipos: ahí los buscan GoogleTest y std::array.
namespace mz::input {

inline bool operator==(const button_state &a, const button_state &b) {
    return a.m_presses == b.m_presses && a.m_releases == b.m_releases && a.m_down == b.m_down;
}

inline bool operator==(const step_input &a, const step_input &b) {
    return a.m_buttons == b.m_buttons && a.m_motion_x == b.m_motion_x &&
           a.m_motion_y == b.m_motion_y;
}

// Bit a bit: la misma cuenta con los mismos números da exactamente lo mismo.
inline bool same_bits(core::vec2 a, core::vec2 b) {
    return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
}

inline bool operator==(const step_actions &a, const step_actions &b) {
    return a.m_buttons == b.m_buttons && same_bits(a.m_move, b.m_move) &&
           same_bits(a.m_guide, b.m_guide);
}

} // namespace mz::input

namespace mz::test {

inline constexpr std::uint64_t ms = 1'000'000;

inline platform::event make_event(platform::event_type type, std::uint64_t at_ns) {
    platform::event made;
    made.m_type = type;
    made.m_timestamp_ns = at_ns;
    return made;
}

inline platform::event key_down(platform::key which, std::uint64_t at_ns) {
    platform::event made = make_event(platform::event_type::key_down, at_ns);
    made.m_key = which;
    return made;
}

inline platform::event key_up(platform::key which, std::uint64_t at_ns) {
    platform::event made = make_event(platform::event_type::key_up, at_ns);
    made.m_key = which;
    return made;
}

inline platform::event button_down(platform::mouse_button which, std::uint64_t at_ns) {
    platform::event made = make_event(platform::event_type::mouse_button_down, at_ns);
    made.m_button = which;
    return made;
}

inline platform::event button_up(platform::mouse_button which, std::uint64_t at_ns) {
    platform::event made = make_event(platform::event_type::mouse_button_up, at_ns);
    made.m_button = which;
    return made;
}

inline platform::event moved(std::int32_t x, std::int32_t y, std::uint64_t at_ns) {
    platform::event made = make_event(platform::event_type::mouse_moved, at_ns);
    made.m_motion = {.m_x = x, .m_y = y};
    return made;
}

// Una arena donde cabe la cola entera.
inline core::arena input_memory() {
    auto created = core::region::create("input", std::size_t{128} << 10U);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región del input");
    return core::arena{std::move(created).value()};
}

} // namespace mz::test
