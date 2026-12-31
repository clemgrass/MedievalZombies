#pragma once

// transform: dónde está una entidad. Y previous_transform: dónde estaba en el paso anterior.
//
// La simulación avanza de a pasos y el render dibuja en cualquier momento entre dos. Dibujar solo
// el último paso se ve a tirones; por eso el render mezcla los dos con el alfa del loop
// (fixed_timestep.h):
//
//   paso anterior ●───────────◆─────● paso actual
//                            alfa
//
// - Lo que se mueve lleva los dos componentes. Lo quieto (la sala) solo lleva transform, y no
//   cuesta nada.
// - La copia la hace el loop al empezar cada paso (game_loop.h), no cada sistema: así ninguno la
//   puede olvidar.
// - Un teletransporte escribe los dos. Si no, se ve a la entidad barrer todo el camino.
// - Una entidad que nace en medio de un paso también: un pedazo cortado hereda el anterior del
//   zombie del que salió.
//
// El precio es que la imagen va hasta un paso atrás de la simulación.

#include "mz/core/component_table.h"
#include "mz/core/mat.h"
#include "mz/core/plane.h"
#include "mz/core/quat.h"
#include "mz/core/state_hasher.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"

#include <string_view>

namespace mz::core {

struct transform {
    static constexpr std::string_view name = "transform";
    vec3 m_position;
    quat m_rotation;
};

// Lo que cuenta para el hash del estado (state_hash.h).
inline void hash_fields(state_hasher &h, const transform &t) {
    MZ_TRACE_ONLY();
    const auto &[position, rotation] = t;
    h.mix(position);
    h.mix(rotation);
}

struct previous_transform {
    static constexpr std::string_view name = "transform anterior";
    // Solo la lee el render, para interpolar: no cuenta para el hash.
    static constexpr bool is_presentation = true;
    transform m_value;
};

// Copia el transform de cada entidad que tiene previous_transform.
void save_previous(const component_table<transform> &transforms,
                   component_table<previous_transform> &previous);

// Lo que se dibuja: la posición en línea recta y la rotación con nlerp, que entre dos pasos
// seguidos casi no se distingue de slerp.
[[nodiscard]] transform interpolate(const transform &previous, const transform &current,
                                    float alpha);

// Del espacio de la entidad al mundo: primero rota y después traslada.
[[nodiscard]] mat4 to_mat4(const transform &t);

// Al revés: un plano del mundo, en el espacio de la entidad. Llevar un plano cuesta mucho menos que
// llevar al mundo cada vértice de la malla que se mide contra él.
[[nodiscard]] plane to_local(const plane &world, const transform &t);

} // namespace mz::core
