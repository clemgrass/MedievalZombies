#pragma once

// query(tablas...): las entidades que tienen todos esos componentes, en orden de id.
//
//   void move(component_table<transform> &transforms, const component_table<body> &bodies) {
//       query(transforms, bodies).for_each([](entity e, transform &t, const body &b) { ... });
//   }
//
// Recibe tablas y no el mundo, así que la usa cualquier sistema del engine, y la firma del
// sistema sigue diciendo qué lee (tabla const) y qué escribe.
//
// Cómo funciona: un AND de los mapas de bits de las tablas, de a 64 entidades. Lo clásico es
// recorrer el denso más chico y preguntar a las demás tablas, pero el denso está en un orden
// que depende de la historia. El AND ya sale en orden de id, y da lo mismo en qué orden se
// pasen las tablas. Su precio es fijo: lee el mapa entero de cada una (64 palabras con 4096
// entidades) aunque casi nadie tenga el componente.

#include "mz/core/assert.h"
#include "mz/core/component_table.h"
#include "mz/core/entity.h"
#include "mz/core/entity_bitmap.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <utility>

namespace mz::core {

// T& si la tabla se escribe, const T& si es const.
template <any_component_table Table>
using component_reference = decltype(*std::declval<Table &>().get(entity{}));

// Lo que devuelve query().
template <any_component_table... Tables> class table_query {
public:
    explicit table_query(Tables &...tables) : m_tables(tables...) {
        const auto &first = std::get<0>(m_tables);
        (check_same_registry(first, tables), ...);
    }

    // Llama a function(entidad, componentes...), con los componentes en el orden de las tablas.
    // Salta las marcadas para destruirse. La función no puede agregar ni quitar en ninguna de
    // estas tablas; Debug lo revisa.
    template <typename Function>
        requires std::invocable<Function &, entity, component_reference<Tables>...>
    void for_each(Function function) const {
        std::apply([&](Tables &...tables) { walk(function, tables...); }, m_tables);
    }

private:
    template <typename First, typename Table>
    static void check_same_registry(const First &first, const Table &table) {
        MZ_CHECK(table.m_entities == first.m_entities,
                 "tabla \"{}\": es de otro registro que \"{}\"", table.name(), first.name());
    }

    template <typename Function, typename First, typename... Rest>
    static void walk(Function &function, First &first, Rest &...rest) {
        const std::array<std::uint64_t, 1 + sizeof...(Rest)> changes_at_start{first.m_changes,
                                                                              rest.m_changes...};
        for_each_in_all(
            first.m_entities->marked(),
            [&](std::uint32_t index) {
                function(first.owner_at(index), first.component_at(index),
                         rest.component_at(index)...);
                std::size_t i = 0;
                first.check_unchanged(changes_at_start[i++]);
                (rest.check_unchanged(changes_at_start[i++]), ...);
            },
            first.m_present, rest.m_present...);
    }

    std::tuple<Tables &...> m_tables;
};

// La consulta guarda referencias a las tablas: se usa en el momento. Con una sola tabla está
// component_table::for_each.
template <any_component_table... Tables>
    requires(sizeof...(Tables) >= 2)
[[nodiscard]] table_query<Tables...> query(Tables &...tables) {
    return table_query<Tables...>{tables...};
}

} // namespace mz::core
