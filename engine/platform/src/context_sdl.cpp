#include "mz/platform/context.h"

#include "dependents.h"
#include "key_sdl.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pen.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_touch.h>
#include <SDL3/SDL_video.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace mz::platform {
namespace {

// SDL es un solo estado por proceso, así que el context también. Variables estáticas de
// función y no globales: se inicializan la primera vez que se usan, sin depender del
// orden en que arrancan los archivos.
bool &context_alive() {
    static bool alive = false;
    return alive;
}

int &open_windows() {
    static int count = 0;
    return count;
}

int &loaded_vulkan_libraries() {
    static int count = 0;
    return count;
}

// Un error del programador. platform está debajo de engine/core, así que no tiene
// MZ_CHECK: escribe el motivo en stderr y aborta.
[[noreturn]] void fail(const char *reason) {
    std::fprintf(stderr, "platform::context: %s\n", reason);
    std::abort();
}

// Si el movimiento son cuentas del sensor. Con el cursor libre, o sin el foco, SDL informa
// píxeles de pantalla con la aceleración del sistema; y el dedo y el lápiz, que SDL también
// convierte en movimientos del mouse, saltan de un punto a otro.
bool is_raw(const SDL_MouseMotionEvent &motion, const detail::motion_state &state) {
    return state.m_window_has_focus && motion.which != SDL_TOUCH_MOUSEID &&
           motion.which != SDL_PEN_MOUSEID &&
           SDL_GetWindowRelativeMouseMode(SDL_GetWindowFromID(motion.windowID));
}

// Las cuentas enteras que ya se completaron. Lo que sobra queda en `fraction` para el evento
// siguiente: Wayland mide en 1/256 de cuenta, y redondear cada evento perdería movimiento.
std::int32_t take_whole_counts(float moved, float &fraction) {
    const float total = fraction + moved;
    const float whole = std::trunc(total);
    fraction = total - whole;
    return static_cast<std::int32_t>(whole);
}

// El evento propio que corresponde a uno de SDL, o vacío si el engine no lo usa. Hay una
// sola ventana, así que no se mira a cuál va dirigido.
std::optional<event> translate(const SDL_Event &sdl_event, detail::motion_state &motion) {
    const auto of_type = [&sdl_event](event_type type) {
        event translated;
        translated.m_type = type;
        translated.m_timestamp_ns = sdl_event.common.timestamp;
        return translated;
    };
    switch (sdl_event.type) {
    // SDL manda los dos al cerrar la única ventana, y QUIT también con SIGINT o SIGTERM.
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return of_type(event_type::quit_requested);
    // En píxeles reales, no el aviso en unidades lógicas (SDL_EVENT_WINDOW_RESIZED): el
    // swapchain se mide en píxeles, y en una pantalla con escala cambian los dos números.
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
        event resized = of_type(event_type::resized);
        resized.m_size = {.m_width = static_cast<std::uint32_t>(sdl_event.window.data1),
                          .m_height = static_cast<std::uint32_t>(sdl_event.window.data2)};
        return resized;
    }
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        motion.m_window_has_focus = true;
        return of_type(event_type::focus_gained);
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        motion.m_window_has_focus = false;
        return of_type(event_type::focus_lost);
    case SDL_EVENT_WINDOW_MINIMIZED:
        return of_type(event_type::minimized);
    case SDL_EVENT_WINDOW_RESTORED:
        return of_type(event_type::restored);
    // Por el scancode (la posición), no por el keycode (la letra que da según la
    // distribución del teclado).
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        event pressed = of_type(sdl_event.type == SDL_EVENT_KEY_DOWN ? event_type::key_down
                                                                     : event_type::key_up);
        pressed.m_key = detail::key_from(sdl_event.key.scancode);
        pressed.m_repeat = sdl_event.key.repeat;
        return pressed;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        event pressed =
            of_type(sdl_event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? event_type::mouse_button_down
                                                                  : event_type::mouse_button_up);
        pressed.m_button = detail::mouse_button_from(sdl_event.button.button);
        return pressed;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        if (!is_raw(sdl_event.motion, motion)) {
            return std::nullopt;
        }
        event moved = of_type(event_type::mouse_moved);
        moved.m_motion = {.m_x = take_whole_counts(sdl_event.motion.xrel, motion.m_fraction_x),
                          .m_y = take_whole_counts(sdl_event.motion.yrel, motion.m_fraction_y)};
        // Todavía no se completó una cuenta en ningún eje: no hay nada que informar.
        if (moved.m_motion.m_x == 0 && moved.m_motion.m_y == 0) {
            return std::nullopt;
        }
        return moved;
    }
    default:
        return std::nullopt;
    }
}

} // namespace

std::optional<context> context::create() {
    if (context_alive()) {
        fail("ya hay un context vivo, y SDL es una sola por proceso");
    }
    // El mouse relativo, siempre en cuentas del sensor. Es lo que SDL hace por defecto, pero una
    // variable de entorno puede cambiarlo, y OVERRIDE es la única prioridad que le gana. Van
    // antes de cada SDL_Init porque SDL_Quit borra las pistas.
    SDL_SetHintWithPriority(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, "0", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_MOUSE_RELATIVE_SPEED_SCALE, "1", SDL_HINT_OVERRIDE);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return std::nullopt;
    }
    context_alive() = true;
    return context{};
}

context::context(context &&other) noexcept
    : m_owns_sdl(std::exchange(other.m_owns_sdl, false)), m_motion(other.m_motion) {}

context::~context() {
    if (!m_owns_sdl) {
        return;
    }
    if (open_windows() != 0) {
        fail("se destruye con una ventana viva; la ventana se destruye antes que su context");
    }
    if (loaded_vulkan_libraries() != 0) {
        fail("se destruye con el loader de Vulkan cargado; vulkan_library se destruye antes "
             "que su context");
    }
    // Cierra todo SDL, y con él el origen del reloj.
    SDL_Quit();
    context_alive() = false;
}

std::optional<event> context::poll_event() {
    SDL_Event sdl_event;
    while (SDL_PollEvent(&sdl_event)) {
        if (std::optional<event> translated = translate(sdl_event, m_motion)) {
            return translated;
        }
    }
    return std::nullopt;
}

std::optional<event> context::wait_event(std::int32_t timeout_ms) {
    SDL_Event sdl_event;
    if (!SDL_WaitEventTimeout(&sdl_event, timeout_ms)) {
        return std::nullopt;
    }
    return translate(sdl_event, m_motion);
}

// SDL cuenta desde que se inició, con CLOCK_MONOTONIC_RAW en Linux: el reloj crudo del
// hardware, que ni el cambio de hora ni el ajuste gradual de NTP tocan. Los timestamps de
// los eventos salen del mismo reloj.
std::uint64_t context::now_ns() const { return SDL_GetTicksNS(); }

std::string_view context::key_label(key which) const {
    // Con key_event en true, SDL aplica lo que haría en un evento: la fila de números de un
    // teclado francés da "1" y no "&", y un teclado cirílico o griego da las letras latinas,
    // que son las que tienen las fuentes del juego.
    const SDL_Keycode letter =
        SDL_GetKeyFromScancode(detail::scancode_of(which), SDL_KMOD_NONE, true);
    // Hasta el espacio son caracteres de control (enter, escape, tab). Las teclas sin un
    // carácter (shift, F1, el teclado numérico) llevan una de las dos máscaras. A todas, SDL les
    // da un nombre en inglés, que aquí no sirve.
    constexpr SDL_Keycode without_character = SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK;
    if (letter <= SDLK_SPACE || letter == SDLK_DELETE || (letter & without_character) != 0) {
        return {};
    }
    // Un texto que SDL guarda hasta cerrarse.
    return SDL_GetKeyName(letter);
}

std::string_view last_error() { return SDL_GetError(); }

namespace detail {

void window_opened() { ++open_windows(); }
void window_closed() { --open_windows(); }

void vulkan_loaded() { ++loaded_vulkan_libraries(); }
void vulkan_unloaded() { --loaded_vulkan_libraries(); }

} // namespace detail

} // namespace mz::platform
