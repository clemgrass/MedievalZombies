#include "mz/input/analog.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <algorithm>
#include <cmath>

namespace mz::input {
namespace {

// Qué parte del recorrido útil lleva un stick de este largo: 0 en la zona interior y 1 en la
// exterior.
float useful_travel(float stick_length, const dead_zone &zone) {
    MZ_ASSERT(zone.m_inner >= 0.0F && zone.m_outer >= 0.0F && zone.m_inner + zone.m_outer < 1.0F,
              "la zona muerta no deja recorrido: {} interior y {} exterior", zone.m_inner,
              zone.m_outer);
    const float useful = 1.0F - zone.m_inner - zone.m_outer;
    return std::clamp((stick_length - zone.m_inner) / useful, 0.0F, 1.0F);
}

// Multiplica por `sensitivity` cerca del centro y siempre da 1 a fondo. Multiplicar y nada más
// dejaría parte del recorrido inalcanzable con menos de 1, y lo cortaría antes de tiempo con más.
// Es el bias de Schlick, "Fast Alternatives to Perlin's Bias and Gain Functions" (Graphics Gems
// IV, 1994), con sensitivity = b / (1 − b).
float bias(float travel, float sensitivity) {
    return sensitivity * travel / (1.0F + (sensitivity - 1.0F) * travel);
}

core::vec2 inverted(core::vec2 value, axis_inversion invert) {
    return {invert.m_x ? -value.m_x : value.m_x, invert.m_y ? -value.m_y : value.m_y};
}

void check_sensitivity([[maybe_unused]] float sensitivity) {
    MZ_ASSERT(sensitivity >= min_sensitivity && sensitivity <= max_sensitivity,
              "la sensibilidad va de {} a {}, y es {}", min_sensitivity, max_sensitivity,
              sensitivity);
}

} // namespace

core::vec2 apply_dead_zone(core::vec2 stick, const dead_zone &zone) {
    MZ_TRACE_ONLY();
    const float length = core::length(stick);
    const float travel = useful_travel(length, zone);
    // También evita dividir por cero: un stick de largo 0 nunca lleva recorrido.
    return travel > 0.0F ? stick * (travel / length) : core::vec2{};
}

core::vec2 shape_stick(core::vec2 stick, const stick_settings &settings) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(settings.m_exponent > 0.0F, "el exponente de la curva es mayor que 0, y es {}",
              settings.m_exponent);
    check_sensitivity(settings.m_sensitivity);

    const float length = core::length(stick);
    const float travel = useful_travel(length, settings.m_dead_zone);
    if (travel <= 0.0F) {
        return {};
    }
    // La curva y la sensibilidad cambian el largo entero y no cada eje: por eje, el stick
    // apuntaría a otro lado.
    const float shaped = bias(std::pow(travel, settings.m_exponent), settings.m_sensitivity);
    return inverted(stick * (shaped / length), settings.m_invert);
}

core::vec2 mouse_degrees(std::int64_t motion_x, std::int64_t motion_y,
                         const mouse_settings &settings) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(settings.m_degrees_per_count > 0.0F,
              "los grados por cuenta del mouse son mayores que 0, y son {}",
              settings.m_degrees_per_count);
    check_sensitivity(settings.m_sensitivity);

    const core::vec2 counts{static_cast<float>(motion_x), static_cast<float>(motion_y)};
    return inverted(counts * (settings.m_degrees_per_count * settings.m_sensitivity),
                    settings.m_invert);
}

bool trigger_down(bool was_down, float value, const trigger_thresholds &thresholds) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(thresholds.m_release >= 0.0F && thresholds.m_release < thresholds.m_press &&
                  thresholds.m_press <= 1.0F,
              "el umbral de soltar ({}) va por debajo del de apretar ({}), los dos de 0 a 1",
              thresholds.m_release, thresholds.m_press);
    return was_down ? value > thresholds.m_release : value >= thresholds.m_press;
}

} // namespace mz::input
