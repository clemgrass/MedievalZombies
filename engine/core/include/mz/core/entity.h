#pragma once

// La entidad y el registro que las crea.
//
// Una entidad no guarda nada: es un handle, un número con generación. Lo que es (un zombie,
// un pedazo) sale de qué componentes tiene, y cada tipo de componente vive en su tabla
// (component_table.h). El mundo (world.h) junta el registro y las tablas.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/handle.h"
#include "mz/core/pool.h"

#include <concepts>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace mz::core {

// Lo que ocupa una entidad en el registro: nada, además de su generación. También es la
// etiqueta que hace de `entity` un tipo distinto de los demás handles.
struct entity_slot {};

using entity = handle<entity_slot>;

// Un componente es datos: se copia byte a byte y no tiene nada que destruir. Declara su
// nombre, que aparece en los mensajes de su tabla:
//
//   struct transform {
//       static constexpr std::string_view name = "transform";
//       vec3 m_position;
//   };
template <typename T>
concept component = std::copyable<T> && std::is_trivially_copyable_v<T> && requires {
    { T::name } -> std::convertible_to<std::string_view>;
};

template <component... Components> class world;

// Qué entidades viven. Un sistema que solo crea entidades recibe el registro; destruirlas es
// del mundo, que además las saca de sus tablas.
//
// El índice de una entidad nueva es el último que se liberó (pool.h): depende de la historia
// de altas y bajas, que en un replay es la misma.
class entity_registry {
public:
    // Pide a `memory` lugar para `capacity` entidades; si no cabe, la arena aborta.
    entity_registry(arena &memory, std::uint32_t capacity)
        : m_slots(memory, capacity, "entidades") {}

    // No se mueve: cada tabla guarda su dirección, para revisar que la entidad que recibe un
    // componente esté viva.
    entity_registry(const entity_registry &) = delete;
    entity_registry &operator=(const entity_registry &) = delete;
    entity_registry(entity_registry &&) = delete;
    entity_registry &operator=(entity_registry &&) = delete;
    ~entity_registry() = default;

    // Una entidad nueva, sin componentes. Lleno, aborta: es una tabla del engine, y su
    // capacidad es un contrato. Lo que el juego llena con sus reglas (los pedazos, los
    // pedidos de corte) tiene su propio tope, más chico, y ahí es donde degrada.
    [[nodiscard]] entity create() {
        MZ_CHECK(m_slots.has_room(), "tabla \"{}\" llena: capacidad {}", m_slots.name(),
                 m_slots.capacity());
        return m_slots.create().value();
    }

    [[nodiscard]] bool is_alive(entity e) const { return m_slots.get(e) != nullptr; }

    // Las entidades vivas, y lo más que hubo a la vez.
    [[nodiscard]] std::uint32_t size() const { return m_slots.size(); }
    [[nodiscard]] std::uint32_t peak() const { return m_slots.peak(); }
    [[nodiscard]] std::uint32_t capacity() const { return m_slots.capacity(); }

private:
    // Privado a propósito: destruir solo aquí dejaría sus componentes en las tablas.
    template <component... Components> friend class world;
    void destroy(entity e) { m_slots.destroy(e); }

    pool<entity_slot> m_slots;
};

} // namespace mz::core
