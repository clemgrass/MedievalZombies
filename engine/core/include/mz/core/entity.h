#pragma once

// La entidad y el registro que las crea.
//
// Una entidad no guarda nada: es un handle, un número con generación. Lo que es (un zombie,
// un pedazo) sale de qué componentes tiene, y cada tipo de componente vive en su tabla
// (component_table.h). El mundo (world.h) junta el registro y las tablas.

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/entity_bitmap.h"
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

// Qué entidades viven, y cuáles se destruyen al terminar el paso. Un sistema que crea o
// destruye entidades recibe el registro, no el mundo.
//
// Destruir va en dos partes. destroy_later() solo marca: se puede llamar en medio de un
// recorrido, porque ninguna tabla cambia. Los recorridos dejan de visitarla desde ese momento,
// pero sigue viva y get() todavía encuentra sus componentes: quien tenga su handle (un evento
// del paso) los puede leer. Al terminar el paso, world::destroy_marked() la destruye.
//
// El índice de una entidad nueva es el último que se liberó (pool.h): depende de la historia
// de altas y bajas, que en un replay es la misma.
class entity_registry {
public:
    // Pide a `memory` lugar para `capacity` entidades; si no cabe, la arena aborta.
    entity_registry(arena &memory, std::uint32_t capacity)
        : m_slots(memory, capacity, "entidades"), m_marked(memory, capacity, "entidades marcadas") {
    }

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

    // Marca a la entidad para destruirla al terminar el paso. Marcarla otra vez no hace nada:
    // dos sistemas pueden decidir lo mismo. Una que ya no vive aborta en todos los builds: su
    // handle quedó de un paso anterior.
    void destroy_later(entity e) {
        MZ_CHECK(is_alive(e),
                 "tabla \"{}\": destroy_later de una entidad que no está viva (índice {}, "
                 "generación {})",
                 m_slots.name(), e.index(), e.generation());
        m_marked.set(e.index());
    }

    // Una entidad marcada sigue viva hasta que termina el paso.
    [[nodiscard]] bool is_alive(entity e) const { return m_slots.get(e) != nullptr; }
    [[nodiscard]] bool is_marked(entity e) const { return is_alive(e) && m_marked.test(e.index()); }

    // La entidad viva con ese índice, o la nula si no hay ninguna.
    [[nodiscard]] entity entity_at(std::uint32_t index) const { return m_slots.handle_at(index); }

    // Llama a function(índice, generación) por cada índice libre, en el orden en que create() los
    // va a entregar.
    template <std::invocable<std::uint32_t, std::uint32_t> Function>
    void for_each_free(Function function) const {
        m_slots.for_each_free(function);
    }

    // Las marcadas, por índice: lo que saltan los recorridos.
    [[nodiscard]] const entity_bitmap &marked() const { return m_marked; }

    // Las entidades vivas, con las marcadas, y lo más que hubo a la vez.
    [[nodiscard]] std::uint32_t size() const { return m_slots.size(); }
    [[nodiscard]] std::uint32_t peak() const { return m_slots.peak(); }
    [[nodiscard]] std::uint32_t capacity() const { return m_slots.capacity(); }

private:
    // Destruye las marcadas y borra las marcas, en orden de id. Antes de cada una llama a
    // take_out(entidad), que la saca de las tablas. Privado a propósito: el registro no conoce
    // las tablas, y destruir solo aquí dejaría los componentes en ellas.
    template <component... Components> friend class world;
    template <std::invocable<entity> Function> void destroy_marked(Function take_out) {
        for (std::uint32_t i = 0; i < m_marked.word_count(); ++i) {
            while (m_marked.word(i) != 0) {
                const std::uint32_t index = entity_bitmap::first_index(i, m_marked.word(i));
                const entity e = m_slots.handle_at(index);
                take_out(e);
                m_slots.destroy(e);
                m_marked.clear(index);
            }
        }
    }

    pool<entity_slot> m_slots;
    entity_bitmap m_marked;
};

} // namespace mz::core
