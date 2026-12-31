#pragma once

// La simulación del juego: con qué empieza el mundo y qué hace un paso.
//
// No conoce la ventana, el teclado ni la GPU: recibe las acciones del jugador y cambia el mundo.
// Por eso la misma traza de input da siempre la misma partida, y los tests la corren sin nada más.

#include "mz/game/cutting.h"
#include "mz/game/game_world.h"
#include "mz/input/action.h"

namespace mz::game {

// La sala y, en su centro, el poste de entrenamiento.
void create_scene(game_world &world);

// Los sistemas de un paso, en orden:
//
//   el corte de prueba   con la tecla: pide cortar el poste o, si ya está cortado, lo repone
//   el corte             cumple los pedidos y crea los pedazos
//   el deslizamiento     los pedazos avanzan y se frenan, desde el mismo paso en que nacen
void simulate_step(game_world &world, const input::step_actions &actions,
                   const step_resources &resources);

} // namespace mz::game
