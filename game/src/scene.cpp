#include "scene.h"

#include "mz/core/component_table.h"
#include "mz/core/cvar.h"
#include "mz/core/entity.h"
#include "mz/core/fixed_timestep.h"
#include "mz/core/query.h"
#include "mz/core/zone.h"

#include <cmath>
#include <numbers>

namespace mz::game {

namespace {

using core::component_table;
using core::entity;
using core::previous_transform;
using core::transform;

// TODO(#152): se va con sway.
MZ_CVAR core::cvar<float> sway_reach{
    {.m_name = "game.sway_reach",
     .m_default = 0.5F,
     .m_min = 0.0F,
     .m_max = 2.0F,
     .m_affects = core::cvar_affects::simulation,
     .m_description = "Cuánto se aleja el poste del centro, en metros"}};

// La posición sale del número de paso y no de sumar un poco cada vez: así no acumula redondeo.
void move_swaying(component_table<sway> &swaying, component_table<transform> &transforms) {
    MZ_ZONE();
    constexpr std::uint32_t seconds_per_turn = 4;
    constexpr std::uint32_t steps_per_turn =
        seconds_per_turn * static_cast<std::uint32_t>(core::fixed_timestep::steps_per_second);
    const float reach = sway_reach.get();

    core::query(swaying, transforms).for_each([reach](entity, sway &s, transform &t) {
        s.m_step = (s.m_step + 1) % steps_per_turn;
        const float turn = static_cast<float>(s.m_step) / static_cast<float>(steps_per_turn);
        t.m_position.m_x = reach * std::sin(turn * 2.0F * std::numbers::pi_v<float>);
    });
}

} // namespace

void create_scene(game_world &world, const renderer::static_mesh &room,
                  const renderer::static_mesh &training_post) {
    const entity still = world.entities().create();
    world.table<transform>().add(still, {});
    world.table<drawable>().add(still, {.m_mesh = &room});

    // En el centro de la sala.
    const entity post = world.entities().create();
    world.table<transform>().add(post, {});
    world.table<previous_transform>().add(post, {});
    world.table<drawable>().add(post, {.m_mesh = &training_post});
    world.table<sway>().add(post, {});
}

void simulate_step(game_world &world) {
    MZ_ZONE();
    move_swaying(world.table<sway>(), world.table<transform>());
}

core::fixed_vector<renderer::mesh_instance> instances_to_draw(const game_world &world, float alpha,
                                                              core::arena &frame_memory) {
    MZ_ZONE();
    const component_table<drawable> &drawables = world.table<drawable>();
    const component_table<previous_transform> &previous = world.table<previous_transform>();
    core::fixed_vector<renderer::mesh_instance> instances{frame_memory, drawables.size(),
                                                          "objetos del frame"};
    core::query(drawables, world.table<transform>())
        .for_each([&](entity e, const drawable &d, const transform &current) {
            const previous_transform *before = previous.get(e);
            const transform shown =
                before != nullptr ? core::interpolate(before->m_value, current, alpha) : current;
            instances.push_back({.m_mesh = d.m_mesh, .m_transform = core::to_mat4(shown)});
        });
    return instances;
}

} // namespace mz::game
