#pragma once

// El pedido de corte: a quién cortar, y por dónde. Lo emite el juego y lo cumple el corte en su
// turno del paso (mz/core/event_queue.h).
//
// Vive aquí y no en el juego porque el corte es quien define qué necesita: el juego está más
// arriba y lo puede ver, y al revés no.

#include "mz/core/entity.h"
#include "mz/core/plane.h"

#include <cstddef>
#include <string_view>

namespace mz::slicing {

struct slice_request {
    static constexpr std::string_view name = "pedidos de corte";
    core::entity m_target;
    // En coordenadas del mundo: quien emite sabe por dónde pasó la hoja, no cómo está guardada la
    // malla. El corte lo lleva al espacio del modelo con la transformación (posición y rotación)
    // que tenía la entidad al emitirse el pedido.
    core::plane m_plane;
};

// Cuántos pedidos caben en la cola de un paso: el tope de pedidos sin cumplir. Los que no se corten
// en su paso pasan a la memoria propia del corte, porque la cola muere con el paso.
inline constexpr std::size_t max_slice_requests = 20;

} // namespace mz::slicing
