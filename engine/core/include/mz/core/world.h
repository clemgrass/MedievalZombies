#pragma once

// world<Components...>: el ECS entero. Junta el registro de entidades y una tabla por cada
// tipo de componente, y es lo único que destruye entidades.
//
//   using game_world = world<transform, body>;
//
//   game_world w{permanent, 4096};
//   const entity e = w.entities().create();
//   w.table<transform>().add(e, {...});
//   w.entities().destroy_later(e); // la marca
//   w.destroy_marked();            // al terminar el paso: sale de todas sus tablas
//
// El juego lista sus componentes una sola vez, en el tipo. Al compilar, destruir una entidad se
// vuelve un remove por tabla: no hay una lista en ejecución donde se pueda olvidar registrar
// una.
//
// Un sistema del engine no conoce el mundo del juego: recibe por parámetro solo las tablas
// que usa. Así su firma dice qué lee y qué escribe.

#include "mz/core/arena.h"
#include "mz/core/component_table.h"
#include "mz/core/entity.h"

#include <concepts>
#include <cstdint>
#include <tuple>

namespace mz::core {

template <component... Components> class world {
public:
    // Pide a `memory` todo lo que el ECS va a usar, para `capacity` entidades. Después no le
    // vuelve a pedir nada. La arena tiene que vivir más que el mundo.
    //
    // Las llaves de m_tables fijan el orden en que se crean las tablas, de izquierda a
    // derecha: con paréntesis, cada compilador elegiría el suyo, y la memoria quedaría
    // repartida distinto.
    world(arena &memory, std::uint32_t capacity)
        : m_entities(memory, capacity),
          m_tables{component_table<Components>{memory, m_entities}...} {}

    [[nodiscard]] entity_registry &entities() { return m_entities; }
    [[nodiscard]] const entity_registry &entities() const { return m_entities; }

    template <component T>
        requires(std::same_as<T, Components> || ...)
    [[nodiscard]] component_table<T> &table() {
        return std::get<component_table<T>>(m_tables);
    }
    template <component T>
        requires(std::same_as<T, Components> || ...)
    [[nodiscard]] const component_table<T> &table() const {
        return std::get<component_table<T>>(m_tables);
    }

    // Destruye las entidades marcadas con destroy_later(): las saca de todas sus tablas y libera
    // sus índices. El game loop la llama al terminar cada paso, nunca durante un recorrido.
    //
    // Va en orden de id porque el registro reusa primero el último índice liberado: el orden
    // en que se destruye decide qué índices reciben las próximas entidades. En orden de marca,
    // eso dependería de qué sistema marcó primero.
    void destroy_marked() {
        m_entities.destroy_marked([this](entity e) { (remove_from(table<Components>(), e), ...); });
    }

private:
    template <component T> static void remove_from(component_table<T> &from, entity e) {
        if (from.contains(e)) {
            from.remove(e);
        }
    }

    // El registro va primero: las tablas guardan su dirección. Por eso el mundo no se copia
    // ni se mueve.
    entity_registry m_entities;
    std::tuple<component_table<Components>...> m_tables;
};

} // namespace mz::core
