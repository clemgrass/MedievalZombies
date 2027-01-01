#pragma once

// piece_store: la geometría de los pedazos que existen, en la CPU. El corte deja su resultado en la
// arena del paso, que muere con él; lo que va a durar se copia aquí.
//
//   piece_store store{permanent, bytes, max_pieces};
//   const piece_handle h = store.create(cut, cut.m_pieces[0]);
//   ...
//   if (const piece_geometry *g = store.get(h)) { ... } // nullptr si ya no existe
//   store.destroy(h);
//
// Por qué en la CPU, si quien la dibuja es la GPU:
//
//   - la simulación no sabe nada de la GPU: corta igual con una pantalla que sin ella, y un frame
//     que no se llega a dibujar no pierde los pedazos;
//   - para volver a cortar un pedazo hay que leerlo, y leer de la memoria de la GPU es muy lento.
//     Con lo que se guarda hoy todavía no alcanza: faltan los orígenes de los vértices
//     (mesh_pieces::m_origins), que dicen cuáles son el mismo lugar.
//
// Son dos piezas: un pool, que le da a cada pedazo su handle, y un offset_allocator, que reparte
// los bytes, porque cada pedazo mide distinto. Cada uno ocupa un solo tramo:
//
//   [ vértices propios │ índices sobre el modelo │ índices propios ]

#include "mz/core/arena.h"
#include "mz/core/handle.h"
#include "mz/core/mesh_format.h"
#include "mz/core/offset_allocator.h"
#include "mz/core/pool.h"
#include "mz/slicing/pieces.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace mz::slicing {

// Un pedazo, con las dos partes en que se dibuja (mz/slicing/pieces.h). Los tramos apuntan al
// almacén, y valen hasta que el pedazo se destruye. Cualquiera de las dos partes puede faltar.
struct piece_geometry {
    std::span<const core::mesh_vertex> m_vertices;
    // Sobre los vértices del modelo.
    std::span<const std::uint16_t> m_model_indices;
    // Sobre m_vertices: la piel y, enseguida, la tapa.
    std::span<const std::uint16_t> m_indices;
    core::allocation m_place;
};

using piece_handle = core::handle<piece_geometry>;

class piece_store {
public:
    // Pide a `memory` todo lo que va a usar: `bytes` de geometría, un múltiplo de 16, para
    // `max_pieces` pedazos a la vez. La arena tiene que vivir más que el almacén.
    piece_store(core::arena &memory, std::uint32_t bytes, std::uint32_t max_pieces);

    // Copia un pedazo de `cut`. Sin lugar, aborta en todos los builds: cuántos pedazos puede haber
    // lo decide el juego, que descarta los viejos antes de llegar al tope.
    [[nodiscard]] piece_handle create(const mesh_pieces &cut, const piece &one);

    // Un handle que ya no vale aborta en todos los builds.
    void destroy(piece_handle old);

    // El pedazo, o nullptr si ya no existe.
    [[nodiscard]] const piece_geometry *get(piece_handle h) const { return m_pieces.get(h); }

    // El pedazo de un handle que tiene que valer. Si ya no existe, aborta en todos los builds.
    [[nodiscard]] const piece_geometry &at(piece_handle h) const { return m_pieces.at(h); }

    // El pedazo que está en ese lugar, de 0 a capacity() − 1, o el handle nulo si está libre.
    [[nodiscard]] piece_handle handle_at(std::uint32_t index) const {
        return m_pieces.handle_at(index);
    }

    // Los pedazos que existen, y cuántos caben.
    [[nodiscard]] std::uint32_t size() const { return m_pieces.size(); }
    [[nodiscard]] std::uint32_t capacity() const { return m_pieces.capacity(); }
    // Los bytes de geometría ocupados, y lo más que se ocupó.
    [[nodiscard]] std::uint32_t used() const { return m_space.used(); }
    [[nodiscard]] std::uint32_t peak() const { return m_space.peak(); }

private:
    core::pool<piece_geometry> m_pieces;
    core::offset_allocator m_space;
    std::byte *m_bytes;
};

} // namespace mz::slicing
