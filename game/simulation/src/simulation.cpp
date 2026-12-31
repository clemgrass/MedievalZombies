#include "mz/game/simulation.h"

#include "mz/core/component_table.h"
#include "mz/core/cvar.h"
#include "mz/core/entity.h"
#include "mz/core/event_queue.h"
#include "mz/core/fixed_timestep.h"
#include "mz/core/plane.h"
#include "mz/core/query.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"
#include "mz/slicing/piece_store.h"
#include "mz/slicing/slice_request.h"

#include <cmath>
#include <numbers>

namespace mz::game {

namespace {

using core::component_table;
using core::entity;
using core::transform;
using core::vec3;
using slicing::slice_request;

// El plano por defecto cruza la madera y la placa. Inclinado, la cámara alcanza a ver las dos
// tapas.
MZ_CVAR core::cvar<float> test_cut_height{
    {.m_name = "game.test_cut_height",
     .m_default = 1.5F,
     .m_min = 0.0F,
     .m_max = 2.5F,
     .m_affects = core::cvar_affects::simulation,
     .m_description = "A qué altura cruza el corte de prueba el eje del poste, en metros"}};
MZ_CVAR core::cvar<float> test_cut_tilt{
    {.m_name = "game.test_cut_tilt",
     .m_default = 30.0F,
     .m_min = -90.0F,
     .m_max = 90.0F,
     .m_affects = core::cvar_affects::simulation,
     .m_description = "Cuánto baja el corte de prueba hacia el frente del poste, en grados"}};
// El máximo queda lejos de 60: con ese freno, un pedazo se detendría en un solo paso.
MZ_CVAR core::cvar<float> piece_drag{
    {.m_name = "game.piece_drag",
     .m_default = 3.0F,
     .m_min = 0.0F,
     .m_max = 30.0F,
     .m_affects = core::cvar_affects::simulation,
     .m_description = "Cuánto se frenan los pedazos: qué parte de su velocidad pierden, por "
                      "segundo"}};

void add_model(game_world &world, model_id which, bool can_be_cut) {
    const entity made = world.entities().create();
    world.table<transform>().add(made, {});
    world.table<model>().add(made, {.m_id = which});
    if (can_be_cut) {
        world.table<sliceable>().add(made, {});
    }
}

core::plane test_cut_plane() {
    const float tilt = test_cut_tilt.get() * std::numbers::pi_v<float> / 180.0F;
    // El frente del poste mira hacia −Z.
    const vec3 normal{0.0F, std::cos(tilt), -std::sin(tilt)};
    return core::plane::through_point(normal, {0.0F, test_cut_height.get(), 0.0F});
}

// Destruye los pedazos, con su geometría, y vuelve a crear el poste.
void put_post_back(game_world &world, slicing::piece_store &pieces) {
    world.table<severed_piece>().for_each([&](entity e, const severed_piece &piece) {
        pieces.destroy(piece.m_geometry);
        world.entities().destroy_later(e);
    });
    add_model(world, model_id::training_post, true);
}

// La tecla del corte de prueba. Dos toques en el mismo paso cuentan como uno.
void test_cut(game_world &world, const input::step_actions &actions, slicing::piece_store &pieces,
              core::event_queue<slice_request> &requests) {
    MZ_ZONE();
    if (actions[input::action::test_cut].m_presses == 0) {
        return;
    }
    const component_table<sliceable> &whole = world.table<sliceable>();
    if (whole.size() == 0) {
        put_post_back(world, pieces);
        return;
    }
    whole.for_each([&](entity e, const sliceable &) {
        requests.emit({.m_target = e, .m_plane = test_cut_plane()});
    });
}

// Los pedazos avanzan y se frenan. Con velocidad v y freno f, el camino total es v / f, dure lo que
// dure el paso: cada uno suma v·dt y después multiplica la velocidad por (1 − f·dt), así que lo
// recorrido es una serie geométrica, que suma v·dt / (f·dt).
void slide(component_table<sliding> &moving, component_table<transform> &transforms) {
    MZ_ZONE();
    constexpr float dt = core::fixed_timestep::step_seconds;
    // Más lenta que esto, se detiene. Una velocidad que solo se achica nunca llega a 0, y termina
    // en números tan chicos (denormales) que la CPU los suma mucho más lento.
    constexpr float slowest = 1e-3F;
    const float kept = 1.0F - piece_drag.get() * dt;

    core::query(moving, transforms).for_each([kept](entity, sliding &s, transform &t) {
        t.m_position = t.m_position + s.m_velocity * dt;
        s.m_velocity = s.m_velocity * kept;
        if (core::length_squared(s.m_velocity) < slowest * slowest) {
            s.m_velocity = {};
        }
    });
}

} // namespace

void create_scene(game_world &world) {
    add_model(world, model_id::room, false);
    add_model(world, model_id::training_post, true);
}

void simulate_step(game_world &world, const input::step_actions &actions,
                   const step_resources &resources) {
    MZ_ZONE();
    core::event_queue<slice_request> requests{resources.m_step_memory, slicing::max_slice_requests};
    test_cut(world, actions, resources.m_pieces, requests);
    cut_requested(requests.read(), world, resources);
    slide(world.table<sliding>(), world.table<transform>());
}

} // namespace mz::game
