#include "input_trace.h"

#include "mz/platform/key.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <string_view>
#include <utility>

namespace mz::game {
namespace {

using platform::event;
using platform::event_type;

// Una línea, armada en la pila. Lo que no quepa se corta.
class line {
public:
    template <typename... Args> void add(std::format_string<Args...> format, Args &&...args) {
        const auto written = std::format_to_n(m_text.data() + m_size,
                                              static_cast<std::ptrdiff_t>(m_text.size() - m_size),
                                              format, std::forward<Args>(args)...);
        m_size = static_cast<std::size_t>(written.out - m_text.data());
    }

    void print() const {
        std::printf("%.*s\n", static_cast<int>(m_size), m_text.data());
        // Con la salida en un archivo o en un pipe, que se vea en el momento.
        std::fflush(stdout);
    }

private:
    std::array<char, 160> m_text{};
    std::size_t m_size = 0;
};

std::string_view describe(event_type type) {
    switch (type) {
    case event_type::quit_requested:
        return "cerrar";
    case event_type::resized:
        return "tamaño nuevo";
    case event_type::focus_gained:
        return "con foco";
    case event_type::focus_lost:
        return "sin foco";
    case event_type::minimized:
        return "minimizada";
    case event_type::restored:
        return "restaurada";
    case event_type::key_down:
    case event_type::mouse_button_down:
        return "baja";
    case event_type::key_up:
    case event_type::mouse_button_up:
        return "sube";
    case event_type::mouse_moved:
        return "mouse";
    }
    return "?";
}

} // namespace

bool input_trace_requested() {
    const char *value = std::getenv("MZ_INPUT_TRACE");
    return value != nullptr && std::string_view{value} == "1";
}

void trace_event(const platform::context &platform, const event &received) {
    // Con signo: la hora de un evento puede quedar un poco después de la lectura.
    const auto age_ns = static_cast<std::int64_t>(platform.now_ns() - received.m_timestamp_ns);
    line text;
    text.add("{:11.6f} s  hace {:7.3f} ms  {}", static_cast<double>(received.m_timestamp_ns) / 1e9,
             static_cast<double>(age_ns) / 1e6, describe(received.m_type));
    switch (received.m_type) {
    case event_type::key_down:
    case event_type::key_up:
        text.add("  {}  escribe \"{}\"{}", platform::key_name(received.m_key),
                 platform.key_label(received.m_key), received.m_repeat ? "  (repetida)" : "");
        break;
    case event_type::mouse_button_down:
    case event_type::mouse_button_up:
        text.add("  {}", platform::mouse_button_name(received.m_button));
        break;
    case event_type::mouse_moved:
        text.add("  {:+} {:+}", received.m_motion.m_x, received.m_motion.m_y);
        break;
    default:
        break;
    }
    text.print();
}

} // namespace mz::game
