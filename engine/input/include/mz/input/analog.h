#pragma once

// analog: de lo que mide un stick, un gatillo o el mouse a lo que usa el juego.
//
//   stick    → zona muerta → curva → sensibilidad → invertir → un vector de largo 0 a 1
//   mouse    → grados por cuenta × sensibilidad → invertir   → grados
//   gatillo  → dos umbrales                                  → apretado o suelto
//
// Son funciones puras: los valores entran como parámetro, y el que llama los deja en su rango
// antes. Uno imposible es un error del programador.
//
// Ninguna cambia el sentido de los ejes, salvo al invertir: si Y crece hacia abajo al entrar,
// sale igual.

#include "mz/core/vec.h"

#include <cstdint>

namespace mz::input {

// Lo que puede elegir el jugador, para el stick y para el mouse.
inline constexpr float min_sensitivity = 0.25F;
inline constexpr float max_sensitivity = 4.0F;

struct axis_inversion {
    bool m_x = false;
    bool m_y = false;
};

// Las dos partes del recorrido del stick que no cuentan. Suman menos de 1.
struct dead_zone {
    // Alrededor del centro: un stick suelto casi nunca vuelve al cero exacto.
    float m_inner = 0.20F;
    // Junto al borde: no todos los sticks llegan a 1.
    float m_outer = 0.05F;
};

struct stick_settings {
    dead_zone m_dead_zone{};
    // Con 1, la salida es proporcional al recorrido. Con más, los movimientos chicos son más
    // finos.
    float m_exponent = 2.0F;
    float m_sensitivity = 1.0F;
    axis_inversion m_invert{};
};

struct mouse_settings {
    // Cuánto gira una cuenta del mouse. No tiene un valor de partida: hay que darle uno.
    float m_degrees_per_count = 0.0F;
    float m_sensitivity = 1.0F;
    axis_inversion m_invert{};
};

// Para apretar hace falta más que para seguir apretado. Con un solo umbral, un gatillo quieto
// justo ahí temblaría entre los dos estados.
struct trigger_thresholds {
    float m_press = 0.30F;
    float m_release = 0.20F;
};

// El stick sin sus zonas muertas: el recorrido entre las dos se estira a 0..1.
//
//   largo del stick   0 ······· 0,20 ─────────────── 0,95 ··· 1
//   largo que sale    0         0                    1        1
//
// Mira el largo del vector y no cada eje, así la dirección no cambia. Y como la salida empieza en
// 0, no hay un salto al salir de la zona. Da el vector cero si el stick no se está usando.
[[nodiscard]] core::vec2 apply_dead_zone(core::vec2 stick, const dead_zone &zone);

// El stick listo para usar: la zona muerta, la curva, la sensibilidad y la inversión. A fondo da
// largo 1 con cualquier sensibilidad: lo que cambia es cuánto responde cerca del centro.
[[nodiscard]] core::vec2 shape_stick(core::vec2 stick, const stick_settings &settings);

// Cuántos grados son estas cuentas del mouse. Ya es un desplazamiento: no se multiplica por el
// tiempo del paso.
[[nodiscard]] core::vec2 mouse_degrees(std::int64_t motion_x, std::int64_t motion_y,
                                       const mouse_settings &settings);

// Si el gatillo está apretado, según cómo estaba y cuánto se hunde ahora, de 0 a 1. Entre los dos
// umbrales sigue como estaba.
[[nodiscard]] bool trigger_down(bool was_down, float value, const trigger_thresholds &thresholds);

} // namespace mz::input
