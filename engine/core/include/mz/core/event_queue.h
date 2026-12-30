#pragma once

// event_queue<T>: las órdenes que un sistema le deja a otro dentro de un mismo paso. Vive en la
// arena del paso y muere con él.
//
//   event_queue<slice_request> requests{step_memory, max_slice_requests};
//   fight(..., requests);        // emite: recibe la cola
//   slice(..., requests.read()); // lee: recibe un std::span<const slice_request>
//
// En vez de llamar al otro sistema en medio de su trabajo, el que emite deja la orden escrita y
// el otro la cumple en su turno. El orden queda a la vista en un solo lugar: la función que corre
// los sistemas. Y la firma de cada uno dice si emite o lee.
//
// Primero emiten todos y después leen todos. La primera lectura cierra la cola: lo que se emita
// más tarde no lo vería quien ya leyó, y se borraría con el paso. Lo que tiene que llegar al paso
// siguiente va en un componente.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/zone.h"

#include <concepts>
#include <cstddef>
#include <span>
#include <string_view>
#include <type_traits>

namespace mz::core {

// Un evento es datos: la arena se vacía sin destruir nada. Declara su nombre, que aparece en los
// mensajes de su cola:
//
//   struct slice_request {
//       static constexpr std::string_view name = "pedidos de corte";
//       ...
//   };
template <typename T>
concept event = std::is_trivially_copyable_v<T> && requires {
    { T::name } -> std::convertible_to<std::string_view>;
};

template <event T> class event_queue {
public:
    // Pide a `step_memory` lugar para `capacity` eventos; si no cabe, la arena aborta.
    event_queue(arena &step_memory, std::size_t capacity)
        : m_events(step_memory, capacity, T::name) {
        MZ_TRACE_ONLY();
    }

    // Agrega el evento al final. Llena, aborta en todos los builds: quien emite con las reglas del
    // juego pregunta antes con full(). Emitir después de read() es un error en el orden de los
    // sistemas y aborta en Debug.
    void emit(const T &added) {
        MZ_TRACE_ONLY();
        MZ_ASSERT(!m_closed,
                  "cola \"{}\": se emitió después de leerla; el sistema que emite tiene que correr "
                  "antes que los que leen",
                  m_events.name());
        m_events.push_back(added);
    }

    [[nodiscard]] bool full() const { return m_events.full(); }

    // Los eventos, en el orden en que se emitieron. No los consume: varios sistemas pueden leer
    // los mismos.
    [[nodiscard]] std::span<const T> read() {
        MZ_TRACE_ONLY();
        m_closed = true;
        return m_events.span();
    }

private:
    fixed_vector<T> m_events;
    bool m_closed = false;
};

} // namespace mz::core
