#pragma once

// Los eventos del sistema operativo que le llegan al engine, con tipos propios: el resto
// del engine nunca ve un evento de SDL. platform traduce los que el engine usa y descarta
// los demás.

#include "mz/platform/key.h"

#include <cstdint>

namespace mz::platform {

// Un tamaño en píxeles reales de la pantalla: lo que mide la imagen que se presenta. En
// una pantalla con escala 2, una ventana de 1280×720 lógicos mide 2560×1440 píxeles.
struct pixel_size {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};

// Cuánto se movió el mouse desde el evento anterior, en cuentas: lo que reporta el sensor,
// sin la aceleración del sistema. Ya es un desplazamiento, así que nunca se multiplica por el
// tiempo del frame. X crece a la derecha, e Y hacia abajo.
struct mouse_motion {
    std::int32_t m_x = 0;
    std::int32_t m_y = 0;
};

enum class event_type : std::uint8_t {
    // Pidieron cerrar el juego: el botón o el atajo del compositor, o una señal (Ctrl+C).
    quit_requested,
    // La ventana cambió de tamaño en píxeles: m_size trae el nuevo.
    resized,
    focus_gained,
    focus_lost,
    // La minimizaron, o volvió a mostrarse. En Windows y X11; en Wayland la app nunca se
    // entera, y no llegan. restored también llega al dejar de estar maximizada.
    minimized,
    restored,
    // Una tecla bajó o subió: m_key dice cuál, y m_repeat si es la repetición automática
    // del sistema con la tecla mantenida.
    key_down,
    key_up,
    // Un botón del mouse bajó o subió: m_button dice cuál.
    mouse_button_down,
    mouse_button_up,
    // El mouse se movió: m_motion dice cuánto. Solo llega con el mouse relativo
    // (window::set_relative_mouse) y con la ventana enfocada.
    mouse_moved,
};

// Un evento. Es un dato plano: m_timestamp_ns vale para todos, y cada uno de los demás
// campos, solo para los tipos que lo nombran.
struct event {
    // Cuándo pasó, en la misma base que context::now_ns(). Es la hora que da el sistema
    // operativo, sin corregir, y no la de la lectura: dos eventos del mismo frame traen
    // horas distintas. Es aproximada (unos 2 ms en Wayland), y puede quedar un poco después
    // de la hora de la lectura. Quien reparte los eventos entre los pasos la acota.
    std::uint64_t m_timestamp_ns = 0;
    pixel_size m_size;
    mouse_motion m_motion;
    event_type m_type = event_type::quit_requested;
    key m_key = key::unknown;
    mouse_button m_button = mouse_button::unknown;
    bool m_repeat = false;
};

} // namespace mz::platform
