// La parte del juego en el ejemplo del diagrama del corte (docs/slicing/diagramas/corte.d2): el
// mismo cubo de SlicingDiagramTest, ahora como entidad, desde el pedido hasta sus pedazos en el
// ECS.

#include "headless_game.h"
#include "test_meshes.h"

#include "mz/core/entity.h"
#include "mz/core/plane.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/game/cutting.h"
#include "mz/game/game_world.h"
#include "mz/slicing/piece_store.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

namespace {

using mz::core::entity;
using mz::core::vec3;
using mz::game::model_id;
using mz::game::severed_piece;
using mz::game::sliding;
using mz::test::kib;
using mz::test::make_region;

std::string describe(vec3 v) { return std::format("({}, {}, {})", v.m_x, v.m_y, v.m_z); }

TEST(GameDiagramTest, WritesTheDiagramExample) {
    const mz::test::test_mesh cube = mz::test::cube();
    mz::game::sliceable_meshes meshes{};
    meshes[static_cast<std::size_t>(model_id::training_post)] = cube.view();

    mz::core::arena permanent{make_region("permanente", 1024 * kib)};
    mz::core::arena step{make_region("paso", 1024 * kib)};
    mz::core::scratch_arenas scratch{make_region("scratch 1", 1024 * kib),
                                     make_region("scratch 2", 1024 * kib)};
    mz::game::game_world world{permanent, 64};
    mz::slicing::piece_store store{permanent, std::uint32_t{64} << 10U, 8};

    // Su base toca el piso.
    const vec3 center{0.0F, 1.0F, 0.0F};
    const entity target = world.entities().create();
    world.table<mz::core::transform>().add(target, {.m_position = center, .m_rotation = {}});
    world.table<mz::game::model>().add(target, {.m_id = model_id::training_post});
    world.table<mz::game::sliceable>().add(target, {});

    const mz::core::plane by{{0.0F, 1.0F, 0.0F}, 1.0F};
    const auto failed = mz::game::slice(
        {.m_target = target, .m_plane = by}, world,
        {.m_meshes = meshes, .m_pieces = store, .m_step_memory = step, .m_scratch = scratch});
    ASSERT_FALSE(failed.has_value());
    world.destroy_marked();
    ASSERT_FALSE(world.entities().is_alive(target));

    std::string stored;
    std::string entities;
    world.table<severed_piece>().for_each([&](entity e, const severed_piece &piece) {
        const mz::slicing::piece_geometry &geometry = *store.get(piece.m_geometry);
        const std::size_t bytes = geometry.m_vertices.size_bytes() +
                                  geometry.m_model_indices.size_bytes() +
                                  geometry.m_indices.size_bytes();
        stored += std::format("\\nlugar {}: {} vértices y {} + {} índices, {} bytes",
                              piece.m_geometry.index(), geometry.m_vertices.size(),
                              geometry.m_model_indices.size(), geometry.m_indices.size(), bytes);
        const sliding *const moves = world.table<sliding>().get(e);
        entities += std::format(
            "\\nentidad {}: el pedazo del lugar {}, {}", e.index(), piece.m_geometry.index(),
            moves != nullptr ? std::format("sale a {} m/s", describe(moves->m_velocity))
                             : std::string{"quieto"});
    });

    const std::string example =
        std::format("# Generado por GameDiagramTest.WritesTheDiagramExample\n"
                    "# (tests/game/diagram_test.cpp). No se edita a mano.\n"
                    "example_slice_request: \"la entidad {}, con el centro del cubo en {}\\n"
                    "plano del mundo: normal {}, distancia {}\" {{class: example}}\n"
                    "example_piece_geometry: \"{} pedazos{}\" {{class: example}}\n"
                    "example_severed_piece: \"la entidad {} ya no existe{}\" {{class: example}}\n",
                    target.index(), describe(center), describe(by.normal()), by.distance(),
                    store.size(), stored, target.index(), entities);
    mz::test::expect_diagram_example("corte.juego.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
