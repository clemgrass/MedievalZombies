#pragma once

// component_table<T>: los componentes de un tipo, uno por entidad que lo tiene. Es un sparse
// set con un mapa de bits al lado.
//
//   component_table<transform> transforms{permanent, entities};
//   transforms.add(e, {...});
//   if (transform *t = transforms.get(e)) { ... } // nullptr si no lo tiene
//   transforms.for_each([](entity e, transform &t) { ... }); // en orden de id
//   transforms.remove(e);
//
// Cómo funciona, con las entidades 0, 3 y 4 (la 1 se fue y la 4 ocupó su lugar):
//
//   mapa de bits   1 0 0 1 1     quién lo tiene: un bit por índice de entidad
//   posiciones     0 - - 2 1     el disperso: índice de entidad → posición en el denso
//   dueños         0 4 3         el denso: de quién es cada componente
//   componentes    A E D         el denso: los componentes, sin huecos
//
// - Agregar pone el componente al final del denso, y quitar mueve el último al hueco (swap
//   and pop). Las dos son O(1): un corte crea y destruye entidades en medio del paso, y
//   mantener el denso ordenado movería todo lo que sigue en cada alta y en cada baja.
// - Por eso el denso queda en un orden que depende de la historia. for_each no lo sigue:
//   recorre el mapa de bits, que solo depende de qué entidades tienen el componente. Dos
//   partidas que llegan al mismo estado por caminos distintos lo recorren igual.
// - El precio es saltar dentro del denso en vez de leerlo seguido.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/entity.h"
#include "mz/core/fixed_vector.h"

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace mz::core {

template <component T> class component_table {
public:
    // Pide a `memory` lugar para todas las entidades que caben en el registro: una tabla
    // nunca se llena antes que él. El registro tiene que vivir más que la tabla.
    component_table(arena &memory, const entity_registry &entities)
        : m_entities(&entities), m_components(memory, entities.capacity(), T::name),
          m_owners(memory, entities.capacity(), T::name),
          m_positions(memory, entities.capacity(), T::name),
          m_present(memory, word_count(entities.capacity()), T::name) {
        while (!m_positions.full()) {
            m_positions.push_back(0);
        }
        while (!m_present.full()) {
            m_present.push_back(0);
        }
    }

    // Le da el componente a una entidad y lo devuelve. Aborta en todos los builds si la
    // entidad no vive (el componente quedaría huérfano) o si ya lo tiene.
    T &add(entity e, const T &value) {
        MZ_CHECK(m_entities->is_alive(e),
                 "tabla \"{}\": add a una entidad que no está viva (índice {}, generación {})",
                 name(), e.index(), e.generation());
        MZ_CHECK(!contains(e), "tabla \"{}\": la entidad {} ya tiene el componente", name(),
                 e.index());
        m_positions[e.index()] = static_cast<std::uint32_t>(m_components.size());
        m_present[e.index() / word_bits] |= bit_of(e);
        m_owners.push_back(e);
        ++m_changes;
        return m_components.emplace_back(value);
    }

    // Le quita el componente a una entidad; si no lo tiene, aborta en todos los builds. El
    // último del denso pasa a su lugar: los punteros a componentes de esta tabla dejan de
    // valer.
    void remove(entity e) {
        MZ_CHECK(contains(e), "tabla \"{}\": la entidad {} no tiene el componente", name(),
                 e.index());
        const std::uint32_t hole = m_positions[e.index()];
        // Si `e` es la última, se copia sobre sí misma y sale igual.
        const std::size_t last = m_components.size() - 1;
        m_components[hole] = m_components[last];
        m_owners[hole] = m_owners[last];
        m_positions[m_owners[hole].index()] = hole;
        m_components.pop_back();
        m_owners.pop_back();
        m_present[e.index() / word_bits] &= ~bit_of(e);
        ++m_changes;
    }

    // Al quitar un componente, su posición queda con el número viejo, que puede ser de otro o
    // de nadie. No importa: vale solo si el dueño que está ahí es `e`. Comparar el handle
    // entero descarta también a una entidad destruida cuyo índice se reusó.
    [[nodiscard]] bool contains(entity e) const {
        return e.index() < m_positions.size() && m_positions[e.index()] < m_owners.size() &&
               m_owners[m_positions[e.index()]] == e;
    }

    // El componente de la entidad, o nullptr si no lo tiene. Vale hasta el próximo remove en
    // esta tabla.
    [[nodiscard]] T *get(entity e) {
        return contains(e) ? &m_components[m_positions[e.index()]] : nullptr;
    }
    [[nodiscard]] const T *get(entity e) const {
        return contains(e) ? &m_components[m_positions[e.index()]] : nullptr;
    }

    // Llama a function(entidad, componente) por cada uno, en orden de id (el índice de la
    // entidad). La función no puede agregar ni quitar en esta tabla; Debug lo revisa.
    template <std::invocable<entity, T &> Function> void for_each(Function function) {
        for_each_position([&](std::uint32_t i) { function(m_owners[i], m_components[i]); });
    }
    template <std::invocable<entity, const T &> Function> void for_each(Function function) const {
        for_each_position([&](std::uint32_t i) { function(m_owners[i], m_components[i]); });
    }

    // Los dueños en el orden del denso, que depende de la historia. Para recorrer la
    // simulación está for_each.
    [[nodiscard]] std::span<const entity> owners() const { return m_owners.span(); }
    [[nodiscard]] std::size_t size() const { return m_components.size(); }
    [[nodiscard]] std::string_view name() const { return m_components.name(); }

private:
    static constexpr std::uint32_t word_bits = 64;

    static constexpr std::size_t word_count(std::size_t entities) {
        return (entities + word_bits - 1) / word_bits;
    }
    static constexpr std::uint64_t bit_of(entity e) {
        return std::uint64_t{1} << (e.index() % word_bits);
    }

    // Las posiciones en el denso, en orden de id. De cada palabra saca el bit prendido más
    // bajo hasta que no queda ninguno: 64 entidades sin el componente cuestan una
    // comparación.
    template <typename Function> void for_each_position(Function function) const {
        const std::uint64_t changes_at_start = m_changes;
        for (std::uint32_t word = 0; word < m_present.size(); ++word) {
            std::uint64_t pending = m_present[word];
            while (pending != 0) {
                const auto bit = static_cast<std::uint32_t>(std::countr_zero(pending));
                pending &= pending - 1; // apaga el bit prendido más bajo
                function(m_positions[(word * word_bits) + bit]);
                MZ_ASSERT(m_changes == changes_at_start,
                          "tabla \"{}\": cambió mientras se recorría", name());
            }
        }
    }

    const entity_registry *m_entities;
    fixed_vector<T> m_components;
    fixed_vector<entity> m_owners;
    fixed_vector<std::uint32_t> m_positions;
    fixed_vector<std::uint64_t> m_present;
    // Cuántas altas y bajas hubo. Con el tamaño no alcanza para notar un cambio: quitar uno y
    // agregar otro lo deja igual.
    std::uint64_t m_changes = 0;
};

} // namespace mz::core
