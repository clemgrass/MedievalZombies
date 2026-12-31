#pragma once

// piece_cache<T>: lo que otro sistema arma a partir de cada pedazo del almacén. En el juego, T es
// la copia del pedazo en la GPU.
//
//   piece_cache<piece_mesh> on_gpu{memory, store.capacity()};
//   ...
//   // una vez por frame
//   on_gpu.drop_dead(store, [&](const piece_mesh &old) { ... });            // los que murieron
//   on_gpu.add_missing(store, [&](const piece_geometry &g) { return ...; }); // los nuevos
//   ...
//   if (const piece_mesh *mesh = on_gpu.get(h)) { ... }
//
// Nadie le avisa que un pedazo nació o murió: compara lo que hay en el almacén con lo que ya tiene.
//
//   almacén   [ A ][ C ][   ]     B murió, y C ocupó su lugar
//   caché     [ A ][ B ][   ]     suelta B y arma C
//
// Por qué comparar y no una lista de avisos: un frame puede tener de 0 a 8 pasos, y a veces no se
// llega a dibujar. Los avisos habría que guardarlos hasta que alguien los lea; la comparación da lo
// mismo cuando se haga, y un pedazo que nació y murió entre dos frames nunca aparece. Su precio es
// recorrer todos los lugares del almacén, que son pocos.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/zone.h"
#include "mz/slicing/piece_store.h"

#include <concepts>
#include <cstdint>
#include <type_traits>

namespace mz::slicing {

template <core::arena_storable T>
    requires std::default_initializable<T>
class piece_cache {
public:
    // `capacity` es la del almacén.
    piece_cache(core::arena &memory, std::uint32_t capacity)
        : m_entries(memory, capacity, "caché de pedazos") {
        while (!m_entries.full()) {
            m_entries.emplace_back();
        }
    }

    // Llama a release(valor) por cada pedazo que ya no existe, y lo olvida.
    template <std::invocable<const T &> Release>
    void drop_dead(const piece_store &store, Release release) {
        MZ_TRACE_ONLY();
        check_capacity(store);
        for (std::uint32_t i = 0; i < store.capacity(); ++i) {
            if (m_entries[i].m_piece != store.handle_at(i)) {
                drop(m_entries[i], release);
            }
        }
    }

    // Llama a function(geometría) por cada pedazo que todavía no tiene su valor. Sirve para saber
    // cuánto van a ocupar antes de armarlos.
    template <std::invocable<const piece_geometry &> Function>
    void for_each_missing(const piece_store &store, Function function) const {
        MZ_TRACE_ONLY();
        check_capacity(store);
        for (std::uint32_t i = 0; i < store.capacity(); ++i) {
            const piece_handle living = store.handle_at(i);
            if (m_entries[i].m_piece != living && !living.is_null()) {
                function(*store.get(living));
            }
        }
    }

    // Arma con make(geometría) el valor de cada pedazo que no lo tiene. Va después de drop_dead():
    // el lugar de uno nuevo puede ser el de uno que murió.
    template <std::invocable<const piece_geometry &> Make>
        requires std::same_as<std::invoke_result_t<Make, const piece_geometry &>, T>
    void add_missing(const piece_store &store, Make make) {
        MZ_TRACE_ONLY();
        check_capacity(store);
        for (std::uint32_t i = 0; i < store.capacity(); ++i) {
            const piece_handle living = store.handle_at(i);
            if (m_entries[i].m_piece != living) {
                MZ_ASSERT(m_entries[i].m_piece.is_null(),
                          "caché de pedazos: add_missing antes de drop_dead, en el lugar {}", i);
                m_entries[i] = {.m_piece = living, .m_value = make(*store.get(living))};
            }
        }
    }

    // Suelta todo, para cerrar.
    template <std::invocable<const T &> Release> void clear(Release release) {
        MZ_TRACE_ONLY();
        for (entry &each : m_entries) {
            drop(each, release);
        }
    }

    // El valor del pedazo, o nullptr si no lo tiene. Vale hasta la próxima llamada que cambie la
    // caché.
    [[nodiscard]] const T *get(piece_handle h) const {
        if (h.is_null() || h.index() >= m_entries.size() || m_entries[h.index()].m_piece != h) {
            return nullptr;
        }
        return &m_entries[h.index()].m_value;
    }

private:
    struct entry {
        // El nulo si el lugar está libre.
        piece_handle m_piece;
        T m_value{};
    };

    template <typename Release> static void drop(entry &old, Release &release) {
        if (!old.m_piece.is_null()) {
            release(old.m_value);
            old.m_piece = {};
        }
    }

    void check_capacity(const piece_store &store) const {
        MZ_CHECK(m_entries.size() == store.capacity(),
                 "{}: tiene lugar para {} y el almacén, para {}", m_entries.name(),
                 m_entries.size(), store.capacity());
    }

    core::fixed_vector<entry> m_entries;
};

} // namespace mz::slicing
