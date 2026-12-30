#pragma once

// state_hash(mundo): todo el estado de la simulación, resumido en un número de 64 bits. Dos
// corridas con el mismo input tienen que dar el mismo; si un paso da otro, ahí se separaron.
//
//   w.destroy_marked();                       // se llama entre pasos, nunca en medio de uno
//   const std::uint64_t hash = state_hash(w);
//
// Qué entra, en este orden:
//
//   registro   cuántas entidades viven, y cada una (índice y generación), en orden de id
//              los índices libres, en el orden en que se van a entregar
//   tablas     por cada una, en el orden en que world<...> las lista:
//              cuántos componentes tiene, y cada uno con su entidad, en orden de id
//
// - Los índices libres entran porque deciden qué handle recibe la próxima entidad, y con él en
//   qué lugar se la recorre. Sin ellos, dos mundos con el mismo hash podrían separarse solos.
// - El orden del denso de cada tabla no entra: ningún sistema lo ve.
// - Cuántos hay va antes de cada lista. Si no, el último componente de una tabla y el primero de
//   la siguiente se confundirían.
//
// Cada componente dice si es estado o no, y el que no lo dice no compila:
//
//   struct health {
//       static constexpr std::string_view name = "vida";
//       int m_points = 0;
//   };
//   inline void hash_fields(state_hasher &h, const health &c) {
//       MZ_TRACE_ONLY();
//       const auto &[points] = c; // con un campo nuevo, esta línea deja de compilar
//       h.mix(points);
//   }
//
//   struct glow { // solo la lee el render
//       static constexpr std::string_view name = "brillo";
//       static constexpr bool is_presentation = true;
//       float m_strength = 0.0F;
//   };
//
// El hash guardado de una partida deja de servir si cambia algo de lo de arriba, también el orden
// de los componentes en world<...>.

#include "mz/core/assert.h"
#include "mz/core/component_table.h"
#include "mz/core/entity.h"
#include "mz/core/state_hasher.h"
#include "mz/core/world.h"
#include "mz/core/zone.h"

#include <concepts>
#include <cstdint>

namespace mz::core {

// Estado de la simulación: tiene una función hash_fields() al lado, en su mismo namespace.
template <typename T>
concept state_component =
    component<T> && requires(state_hasher &h, const T &value) { hash_fields(h, value); };

// Solo para mostrar: la simulación no lo lee, y el hash lo salta.
template <typename T>
concept presentation_component = component<T> && requires { requires T::is_presentation; };

// Una de las dos cosas, y no las dos.
template <typename T>
concept hashable_component = (state_component<T> != presentation_component<T>);

namespace detail {

inline void hash_registry(state_hasher &h, const entity_registry &entities) {
    MZ_TRACE_ONLY();
    h.mix(entities.size());
    for (std::uint32_t i = 0; i < entities.capacity(); ++i) {
        const entity e = entities.entity_at(i);
        if (!e.is_null()) {
            h.mix(e);
        }
    }
    entities.for_each_free([&](std::uint32_t index, std::uint32_t generation) {
        h.mix(index);
        h.mix(generation);
    });
}

template <hashable_component T>
void hash_table(state_hasher &h, const component_table<T> &components) {
    MZ_TRACE_ONLY();
    if constexpr (state_component<T>) {
        h.mix(static_cast<std::uint32_t>(components.size()));
        components.for_each([&](entity e, const T &value) {
            h.mix(e);
            hash_fields(h, value);
        });
    }
}

} // namespace detail

// Con entidades marcadas para destruirse, el paso no terminó: los recorridos ya las saltan y el
// registro todavía las cuenta. Debug lo revisa.
template <hashable_component... Components>
[[nodiscard]] std::uint64_t state_hash(const world<Components...> &w) {
    // No es MZ_ZONE porque es una plantilla: su zona quedaría en el binario del juego y no en el de
    // engine_core, donde la busca tools/ci/zones.sh. La zona va en quien la llama.
    MZ_TRACE_ONLY();
    MZ_ASSERT(!w.entities().marked().any(),
              "state_hash con entidades marcadas para destruirse: va después de destroy_marked()");
    state_hasher h;
    detail::hash_registry(h, w.entities());
    (detail::hash_table(h, w.template table<Components>()), ...);
    return h.value();
}

// Un mundo donde cada componente dice si es estado. El juego lo comprueba con un static_assert al
// lado de su mundo.
template <typename World>
concept hashable_world = requires(const World &w) {
    { state_hash(w) } -> std::same_as<std::uint64_t>;
};

} // namespace mz::core
