#pragma once

// release_queue<T>: lo que el juego ya soltó, pero la GPU quizás todavía usa. Cada cosa espera
// con el número del frame en que se soltó, y se libera cuando la GPU terminó ese frame.
//
//   release_queue<piece> old_pieces{arena, 512, "pedazos por liberar"};
//   ...
//   old_pieces.retire(cut, frames.started());        // el juego ya no lo dibuja más
//   ...
//   std::optional<frame> current = frames.begin(output);
//   old_pieces.collect(frames.completed(),           // recién aquí su lugar queda libre
//                      [&](const piece &old) { memory.free_piece(old); });
//
//   frame 4   dibuja el pedazo
//   frame 5   lo dibuja, y el juego lo suelta: retire(pedazo, 5)
//   frame 6   al empezar, la GPU terminó el 4. El 5 quizás sigue en curso: espera
//   frame 7   al empezar, la GPU terminó el 5: se libera
//
// Sin la cola, el lugar podría pasar a otro pedazo mientras la GPU todavía dibuja el viejo. La
// alternativa, esperar a la GPU al soltar cada cosa, es una pausa en medio del frame.
//
// Una cola por tipo de recurso: T es un valor simple (piece, buffer, image). La cola solo lo
// guarda; cómo se libera lo dice collect(). Llena, aborta con su nombre. Al cerrar, se vacía con
// frame_loop::finish() y un último collect().

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/fixed_vector.h"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mz::gpu {

template <core::arena_storable T> class release_queue {
public:
    // Pide a `memory` lugar para `capacity` cosas esperando a la vez. El nombre aparece en los
    // mensajes y tiene que vivir más que la cola (un literal).
    release_queue(core::arena &memory, std::size_t capacity, std::string_view name)
        : m_waiting(memory, capacity, name) {}

    // `frame` es el último que pudo usarlo: frame_loop::started(). Nunca es menor que el del
    // retire() anterior.
    void retire(const T &value, std::uint64_t frame) {
        MZ_ASSERT(m_waiting.empty() || m_waiting[m_waiting.size() - 1].m_frame <= frame,
                  "\"{}\": se soltó algo del frame {} después del {}", m_waiting.name(), frame,
                  m_waiting[m_waiting.size() - 1].m_frame);
        m_waiting.push_back({.m_value = value, .m_frame = frame});
    }

    // Llama a `release` con cada cosa de los frames hasta `completed` (frame_loop::completed()),
    // en el orden en que se soltaron. `release` no puede llamar a retire().
    template <std::invocable<const T &> Release>
    void collect(std::uint64_t completed, Release release) {
        // Están ordenadas por frame: las listas son las primeras.
        std::size_t ready = 0;
        while (ready < m_waiting.size() && m_waiting[ready].m_frame <= completed) {
            release(m_waiting[ready].m_value);
            ++ready;
        }
        // Las que siguen esperando pasan al comienzo. Son pocas y chicas: copiarlas es más simple
        // que un arreglo circular.
        std::ranges::move(m_waiting.span().subspan(ready), m_waiting.begin());
        for (std::size_t i = 0; i < ready; ++i) {
            m_waiting.pop_back();
        }
    }

    [[nodiscard]] std::size_t size() const { return m_waiting.size(); }
    [[nodiscard]] std::size_t capacity() const { return m_waiting.capacity(); }
    [[nodiscard]] bool empty() const { return m_waiting.empty(); }

private:
    struct waiting {
        T m_value;
        std::uint64_t m_frame;
    };

    core::fixed_vector<waiting> m_waiting;
};

} // namespace mz::gpu
