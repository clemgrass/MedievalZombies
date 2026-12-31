#include "drawing.h"

#include "mz/core/assert.h"
#include "mz/core/component_table.h"
#include "mz/core/entity.h"
#include "mz/core/query.h"
#include "mz/core/transform.h"
#include "mz/core/zone.h"
#include "mz/renderer/piece_mesh.h"

#include <cstddef>

namespace mz::game {

using core::component_table;
using core::entity;
using core::previous_transform;
using core::transform;

core::fixed_vector<renderer::mesh_instance> instances_to_draw(const game_world &world,
                                                              const model_meshes &meshes,
                                                              const gpu_pieces &pieces, float alpha,
                                                              core::arena &frame_memory) {
    MZ_ZONE();
    const component_table<model> &models = world.table<model>();
    const component_table<previous_transform> &previous = world.table<previous_transform>();
    const component_table<severed_piece> &severed = world.table<severed_piece>();
    core::fixed_vector<renderer::mesh_instance> instances{frame_memory, models.size(),
                                                          "objetos del frame"};
    core::query(models, world.table<transform>())
        .for_each([&](entity e, const model &m, const transform &current) {
            const previous_transform *const before = previous.get(e);
            const transform shown =
                before != nullptr ? core::interpolate(before->m_value, current, alpha) : current;
            const severed_piece *const part = severed.get(e);
            const renderer::piece_mesh *const mesh =
                part != nullptr ? pieces.get(part->m_geometry) : nullptr;
            // Sin su malla, mesh_pass dibujaría el modelo entero.
            MZ_ASSERT(part == nullptr || mesh != nullptr,
                      "un pedazo no está en la GPU: falta gpu_pieces::sync()");
            instances.push_back({.m_mesh = &meshes[static_cast<std::size_t>(m.m_id)],
                                 .m_piece = mesh,
                                 .m_transform = core::to_mat4(shown)});
        });
    return instances;
}

} // namespace mz::game
