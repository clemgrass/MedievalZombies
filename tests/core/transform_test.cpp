#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/mat.h"
#include "mz/core/plane.h"
#include "mz/core/quat.h"
#include "mz/core/region.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/core/world.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <numbers>
#include <utility>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::interpolate;
using mz::core::plane;
using mz::core::previous_transform;
using mz::core::quat;
using mz::core::region;
using mz::core::transform;
using mz::core::vec3;

constexpr float half_turn = std::numbers::pi_v<float>;
constexpr vec3 up{0.0F, 1.0F, 0.0F};

arena make_arena() {
    auto created = region::create("transform", std::size_t{16} << 10U);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

TEST(TransformTest, TheMatrixRotatesFirstAndThenMoves) {
    const transform t{.m_position = {10.0F, 0.0F, 0.0F},
                      .m_rotation = quat::from_axis_angle(up, half_turn / 2.0F)};
    // Un cuarto de vuelta alrededor de Y lleva X a −Z.
    const vec3 moved = transform_point(to_mat4(t), {1.0F, 2.0F, 0.0F});
    EXPECT_TRUE(nearly_equal(moved, vec3{10.0F, 2.0F, -1.0F}, 1e-5F));
}

TEST(TransformTest, InterpolatesPositionAndRotation) {
    const transform before{.m_position = {0.0F, 0.0F, 0.0F}, .m_rotation = {}};
    const transform now{.m_position = {4.0F, 0.0F, -2.0F},
                        .m_rotation = quat::from_axis_angle(up, half_turn / 2.0F)};
    const transform half = interpolate(before, now, 0.5F);
    EXPECT_TRUE(nearly_equal(half.m_position, vec3{2.0F, 0.0F, -1.0F}, 1e-6F));
    EXPECT_TRUE(nearly_equal(half.m_rotation, quat::from_axis_angle(up, half_turn / 4.0F), 1e-6F));
}

TEST(TransformTest, AlphaZeroIsThePreviousStep) {
    const transform before{.m_position = {1.0F, 2.0F, 3.0F}, .m_rotation = {}};
    const transform now{.m_position = {4.0F, 5.0F, 6.0F}, .m_rotation = {}};
    EXPECT_TRUE(nearly_equal(interpolate(before, now, 0.0F).m_position, before.m_position, 0.0F));
}

// El tajo llega en coordenadas del mundo, y la malla está en las suyas: medir un punto desde el
// plano tiene que dar lo mismo en los dos espacios.
TEST(TransformTest, APlaneInLocalSpaceMeasuresTheSame) {
    const transform t{.m_position = {10.0F, -2.0F, 3.0F},
                      .m_rotation =
                          quat::from_axis_angle(normalize(vec3{1.0F, 2.0F, -1.0F}), 0.7F)};
    const plane world =
        plane::through_point(normalize(vec3{0.5F, 1.0F, 0.25F}), {9.0F, 0.0F, 1.0F});
    const plane local = to_local(world, t);
    for (const vec3 point : {vec3{0.0F, 0.0F, 0.0F}, vec3{1.0F, 0.0F, 0.0F}, vec3{0.0F, 2.0F, 0.0F},
                             vec3{-1.0F, 0.5F, 3.0F}}) {
        EXPECT_NEAR(signed_distance(local, point),
                    signed_distance(world, transform_point(to_mat4(t), point)), 1e-5F);
    }
}

// Un cuarto de vuelta alrededor de Y lleva el X del modelo al −Z del mundo: un plano que mira a −Z
// en el mundo mira a X en el modelo. Está a 4 m del origen del mundo, y el modelo, a 3.
TEST(TransformTest, APlaneInLocalSpaceTurnsTheOtherWay) {
    const transform t{.m_position = {0.0F, 0.0F, -3.0F},
                      .m_rotation = quat::from_axis_angle(up, half_turn / 2.0F)};
    const plane local = to_local(plane{{0.0F, 0.0F, -1.0F}, 4.0F}, t);
    EXPECT_TRUE(nearly_equal(local.normal(), vec3{1.0F, 0.0F, 0.0F}, 1e-6F));
    EXPECT_NEAR(local.distance(), 1.0F, 1e-6F);
}

TEST(SavePreviousTest, CopiesOnlyTheEntitiesThatAskForIt) {
    arena memory = make_arena();
    mz::core::world<transform, previous_transform> w{memory, 8};
    const entity moving = w.entities().create();
    const entity still = w.entities().create();
    w.table<transform>().add(moving, {.m_position = {5.0F, 0.0F, 0.0F}, .m_rotation = {}});
    w.table<transform>().add(still, {.m_position = {7.0F, 0.0F, 0.0F}, .m_rotation = {}});
    w.table<previous_transform>().add(moving, {});

    save_previous(w.table<transform>(), w.table<previous_transform>());

    const previous_transform *saved = w.table<previous_transform>().get(moving);
    ASSERT_NE(saved, nullptr);
    EXPECT_TRUE(nearly_equal(saved->m_value.m_position, vec3{5.0F, 0.0F, 0.0F}, 0.0F));
    EXPECT_EQ(w.table<previous_transform>().get(still), nullptr);
}

} // namespace
