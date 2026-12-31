// El sistema del corte solo, sin el teclado: qué hace con cada pedido.

#include "mz/game/cutting.h"

#include "headless_game.h"

#include "mz/core/entity.h"
#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/quat.h"
#include "mz/core/state_hash.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/game/game_world.h"
#include "mz/slicing/cut.h"
#include "mz/slicing/slice_request.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <string_view>
#include <variant>

namespace {

using mz::core::entity;
using mz::core::plane;
using mz::core::previous_transform;
using mz::core::quat;
using mz::core::transform;
using mz::core::vec3;
using mz::game::model;
using mz::game::model_id;
using mz::game::severed_piece;
using mz::game::sliceable;
using mz::game::sliding;
using mz::slicing::cut_error;
using mz::slicing::slice_request;
using mz::test::kib;
using mz::test::make_region;

class CuttingTest : public testing::Test {
protected:
    CuttingTest() { use(m_post.view()); }

    void use(const mz::slicing::sliceable_mesh &mesh) {
        m_meshes[static_cast<std::size_t>(model_id::training_post)] = mesh;
    }

    entity add_target(const transform &at) {
        const entity e = m_world.entities().create();
        m_world.table<transform>().add(e, at);
        m_world.table<model>().add(e, {.m_id = model_id::training_post});
        m_world.table<sliceable>().add(e, {});
        return e;
    }

    mz::game::step_resources resources() {
        return {.m_meshes = m_meshes,
                .m_pieces = m_store,
                .m_step_memory = m_step,
                .m_scratch = m_scratch};
    }

    mz::test::cooked_post m_post;
    mz::game::sliceable_meshes m_meshes{};
    mz::core::arena m_permanent{make_region("permanente", 1024 * kib)};
    mz::core::arena m_step{make_region("paso", 1024 * kib)};
    mz::core::scratch_arenas m_scratch{make_region("scratch 1", 1024 * kib),
                                       make_region("scratch 2", 1024 * kib)};
    mz::game::game_world m_world{m_permanent, 64};
    mz::slicing::piece_store m_store{m_permanent, std::uint32_t{256} << 10U, 16};
};
class CuttingDeathTest : public CuttingTest {};

// Una malla rota: un solo triángulo. El plano y = 1 lo cruza, y la línea que deja no se cierra.
struct lone_triangle {
    std::array<mz::core::mesh_vertex, 3> m_vertices{};
    std::array<std::uint32_t, 3> m_numbers{0, 1, 2};
    std::array<std::uint32_t, 3> m_shells{};

    lone_triangle() {
        m_vertices[0].m_position = {-1.0F, 0.0F, 0.0F};
        m_vertices[1].m_position = {1.0F, 0.0F, 0.0F};
        m_vertices[2].m_position = {0.0F, 2.0F, 0.0F};
    }
    [[nodiscard]] mz::slicing::sliceable_mesh view() const {
        return {.m_vertices = m_vertices,
                .m_indices = m_numbers,
                .m_weld = m_numbers,
                .m_shells = m_shells};
    }
};

const plane at_one_meter{{0.0F, 1.0F, 0.0F}, 1.0F};

// Fuera de debug el juego sigue: el poste tiene que quedar como estaba.
TEST_F(CuttingTest, ABrokenMeshLeavesTheWorldAsItWas) {
    const lone_triangle broken;
    use(broken.view());
    const entity target = add_target({});
    const std::uint64_t before = mz::core::state_hash(m_world);

    const auto failed =
        mz::game::slice({.m_target = target, .m_plane = at_one_meter}, m_world, resources());
    EXPECT_TRUE(failed && std::holds_alternative<mz::slicing::open_contour>(*failed));
    EXPECT_FALSE(m_world.entities().is_marked(target));
    m_world.destroy_marked();
    EXPECT_EQ(mz::core::state_hash(m_world), before);
    EXPECT_EQ(m_store.size(), 0U);
}

TEST_F(CuttingTest, APlaneThatMissesChangesNothing) {
    const entity target = add_target({});
    const plane above{{0.0F, 1.0F, 0.0F}, 10.0F};
    EXPECT_FALSE(
        mz::game::slice({.m_target = target, .m_plane = above}, m_world, resources()).has_value());
    EXPECT_FALSE(m_world.entities().is_marked(target));
    EXPECT_EQ(m_world.entities().size(), 1U);
}

// El primero ya lo cortó, y la entidad sigue viva hasta que termina el paso.
TEST_F(CuttingTest, ASecondRequestForTheSameTargetIsSkipped) {
    const entity target = add_target({});
    const std::array requests{slice_request{.m_target = target, .m_plane = at_one_meter},
                              slice_request{.m_target = target, .m_plane = at_one_meter}};
    mz::game::cut_requested(requests, m_world, resources());
    m_world.destroy_marked();
    const std::uint32_t pieces = m_store.size();
    EXPECT_GT(pieces, 0U);
    EXPECT_EQ(m_world.entities().size(), pieces);

    // Un solo corte del mismo plano da la misma cantidad.
    const entity other = add_target({});
    EXPECT_FALSE(mz::game::slice({.m_target = other, .m_plane = at_one_meter}, m_world, resources())
                     .has_value());
    EXPECT_EQ(m_store.size(), 2 * pieces);
}

// El pedido viene en coordenadas del mundo. El blanco está corrido y acostado: su eje Y es el X del
// mundo, así que el plano x = 6 lo cruza a un metro de su base, que está en x = 5.
TEST_F(CuttingTest, ThePlaneIsInTheWorld) {
    const transform lying{
        .m_position = {5.0F, 0.0F, 0.0F},
        .m_rotation = quat::from_axis_angle({0.0F, 0.0F, 1.0F}, -std::numbers::pi_v<float> / 2.0F)};
    const entity target = add_target(lying);
    const plane across{{1.0F, 0.0F, 0.0F}, 6.0F};
    ASSERT_FALSE(
        mz::game::slice({.m_target = target, .m_plane = across}, m_world, resources()).has_value());
    m_world.destroy_marked();

    ASSERT_GT(m_world.table<severed_piece>().size(), 0U);
    std::uint32_t moving = 0;
    m_world.table<severed_piece>().for_each([&](entity e, const severed_piece &) {
        const transform &at = *m_world.table<transform>().get(e);
        EXPECT_TRUE(mz::core::nearly_equal(at.m_position, lying.m_position, 0.0F));
        const sliding *const moves = m_world.table<sliding>().get(e);
        if (moves != nullptr) {
            ++moving;
            // Se aleja a lo largo de la normal del mundo.
            EXPECT_TRUE(mz::core::nearly_equal(moves->m_velocity, {1.5F, 0.0F, 0.0F}, 1e-6F));
        }
    });
    EXPECT_GT(moving, 0U);
    EXPECT_LT(moving, m_world.table<severed_piece>().size());
}

// Si el blanco se movía, el render interpola sus pedazos desde donde estaba él.
TEST_F(CuttingTest, PiecesInheritWhereTheTargetWas) {
    const entity target = add_target({.m_position = {1.0F, 0.0F, 0.0F}, .m_rotation = {}});
    m_world.table<previous_transform>().add(
        target, {.m_value = {.m_position = {0.5F, 0.0F, 0.0F}, .m_rotation = {}}});
    ASSERT_FALSE(
        mz::game::slice({.m_target = target, .m_plane = at_one_meter}, m_world, resources())
            .has_value());
    m_world.destroy_marked();
    ASSERT_GT(m_world.table<previous_transform>().size(), 0U);
    m_world.table<previous_transform>().for_each([](entity, const previous_transform &before) {
        EXPECT_TRUE(mz::core::nearly_equal(before.m_value.m_position, {0.5F, 0.0F, 0.0F}, 0.0F));
    });
}

TEST(DescribeCutErrorTest, SaysWhatIsWrongWithTheMesh) {
    std::array<char, 256> buffer{};
    EXPECT_EQ(mz::game::describe(cut_error{mz::slicing::open_contour{.m_point = 7}}, buffer),
              "No se cortó: la malla no es cerrada. El contorno se rompe en el punto 7.");
    EXPECT_EQ(
        mz::game::describe(cut_error{mz::slicing::oversized_piece{.m_vertices = 70'000}}, buffer),
        "No se cortó: un pedazo necesita 70000 vértices propios, y caben 65536.");
}

TEST_F(CuttingDeathTest, ABrokenMeshAbortsInDebug) {
    const lone_triangle broken;
    use(broken.view());
    const std::array requests{slice_request{.m_target = add_target({}), .m_plane = at_one_meter}};
    EXPECT_DEATH(mz::game::cut_requested(requests, m_world, resources()),
                 "No se cortó: la malla no es cerrada");
}

} // namespace
