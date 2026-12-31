// El corte de prueba jugado con el teclado: C parte el poste, los pedazos de arriba se separan, y
// C otra vez lo repone.

#include "mz/game/simulation.h"

#include "headless_game.h"

#include "mz/core/entity.h"
#include "mz/core/query.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/game/game_world.h"
#include "mz/platform/key.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace {

using mz::core::entity;
using mz::core::previous_transform;
using mz::core::transform;
using mz::core::vec3;
using mz::game::model;
using mz::game::model_id;
using mz::game::severed_piece;
using mz::game::sliceable;
using mz::game::sliding;
using mz::platform::key;
using mz::test::headless_game;
using mz::test::ms;
using mz::test::pressed;
using mz::test::released;

// Los valores por defecto de las CVars: el plano, inclinado 30° hacia el frente (−Z), y la
// velocidad con que salen los pedazos.
const vec3 cut_normal{0.0F, std::cos(std::numbers::pi_v<float> / 6.0F),
                      -std::sin(std::numbers::pi_v<float> / 6.0F)};
constexpr float piece_speed = 1.5F;
constexpr float piece_drag = 3.0F;
constexpr float step_seconds = 1.0F / 60.0F;

void expect_near(vec3 actual, vec3 expected, float tolerance) {
    EXPECT_NEAR(actual.m_x, expected.m_x, tolerance);
    EXPECT_NEAR(actual.m_y, expected.m_y, tolerance);
    EXPECT_NEAR(actual.m_z, expected.m_z, tolerance);
}

entity the_post(headless_game &game) {
    EXPECT_EQ(game.world().table<sliceable>().size(), 1U);
    return game.world().table<sliceable>().owners()[0];
}

// Dónde está cada pedazo: los que se deslizan y los que no.
struct positions {
    std::vector<vec3> m_moving;
    std::vector<vec3> m_still;
};
positions pieces_of(headless_game &game) {
    positions found;
    mz::core::query(game.world().table<severed_piece>(), game.world().table<transform>())
        .for_each([&](entity e, const severed_piece &, const transform &t) {
            const bool moves = game.world().table<sliding>().contains(e);
            (moves ? found.m_moving : found.m_still).push_back(t.m_position);
        });
    return found;
}

TEST(SimulationTest, StartsWithThePostWhole) {
    headless_game game;
    game.run_steps(10);
    EXPECT_EQ(game.world().entities().size(), 2U);
    EXPECT_EQ(game.world().table<severed_piece>().size(), 0U);
    EXPECT_EQ(game.world().table<model>().get(the_post(game))->m_id, model_id::training_post);
}

// El plano cruza la madera y la placa, que son dos cáscaras: dos pedazos de cada lado.
TEST(SimulationTest, TheKeySplitsThePostInFour) {
    headless_game game{{pressed(key::c, 5 * ms), released(key::c, 10 * ms)}};
    const entity post = the_post(game);
    game.run_steps(1);

    EXPECT_FALSE(game.world().entities().is_alive(post));
    EXPECT_EQ(game.world().table<sliceable>().size(), 0U);
    EXPECT_EQ(game.pieces().size(), 4U);
    ASSERT_EQ(game.world().table<severed_piece>().size(), 4U);
    game.world().table<severed_piece>().for_each([&](entity e, const severed_piece &piece) {
        EXPECT_NE(game.pieces().get(piece.m_geometry), nullptr);
        ASSERT_NE(game.world().table<model>().get(e), nullptr);
        EXPECT_EQ(game.world().table<model>().get(e)->m_id, model_id::training_post);
    });
    const positions pieces = pieces_of(game);
    EXPECT_EQ(pieces.m_moving.size(), 2U);
    EXPECT_EQ(pieces.m_still.size(), 2U);
}

// Los pedazos nacen en medio del paso y se mueven en ese mismo paso: el render los tiene que ver
// salir de donde estaba el poste.
TEST(SimulationTest, PiecesMoveFromTheFirstStep) {
    headless_game game{{pressed(key::c, 5 * ms)}};
    game.run_steps(1);
    const positions pieces = pieces_of(game);
    ASSERT_EQ(pieces.m_moving.size(), 2U);
    for (const vec3 position : pieces.m_moving) {
        expect_near(position, cut_normal * (piece_speed * step_seconds), 1e-6F);
    }
    game.world().table<previous_transform>().for_each([](entity, const previous_transform &before) {
        expect_near(before.m_value.m_position, {}, 0.0F);
    });
}

// Los de un mismo lado se mueven igual, para que el poste se vea partido en dos y no en cuatro. Los
// de abajo quedan plantados: si no, se hundirían en el piso.
TEST(SimulationTest, OnlyTheUpperSideMovesAndItStops) {
    headless_game game{{pressed(key::c, 5 * ms)}};
    game.run_steps(360);
    const positions pieces = pieces_of(game);
    ASSERT_EQ(pieces.m_moving.size(), 2U);
    for (const vec3 position : pieces.m_moving) {
        // Lo que recorre con ese freno: velocidad / freno.
        expect_near(position, cut_normal * (piece_speed / piece_drag), 1e-3F);
    }
    expect_near(pieces.m_moving[0], pieces.m_moving[1], 0.0F);
    ASSERT_EQ(pieces.m_still.size(), 2U);
    for (const vec3 position : pieces.m_still) {
        expect_near(position, {}, 0.0F);
    }
    // Quietos del todo: una velocidad que solo se achica termina en números denormales, lentos.
    game.world().table<sliding>().for_each(
        [](entity, const sliding &s) { expect_near(s.m_velocity, {}, 0.0F); });
}

TEST(SimulationTest, TheKeyAgainPutsThePostBack) {
    headless_game game{{pressed(key::c, 5 * ms), released(key::c, 10 * ms),
                        pressed(key::c, 500 * ms), released(key::c, 510 * ms)}};
    game.run_steps(60);
    EXPECT_EQ(game.world().entities().size(), 2U);
    EXPECT_EQ(game.world().table<severed_piece>().size(), 0U);
    EXPECT_EQ(game.pieces().size(), 0U);
    EXPECT_EQ(game.pieces().used(), 0U);
    expect_near(game.world().table<transform>().get(the_post(game))->m_position, {}, 0.0F);
}

TEST(SimulationTest, HoldingTheKeyCutsOnlyOnce) {
    headless_game game{{pressed(key::c, 5 * ms)}};
    game.run_steps(120);
    EXPECT_EQ(game.world().table<severed_piece>().size(), 4U);
}

// Repetir el corte no gasta más memoria: lo que ocupaban los pedazos vuelve al almacén.
TEST(SimulationTest, CuttingAgainAndAgainUsesTheSameMemory) {
    std::vector<mz::platform::event> trace;
    for (std::uint64_t i = 0; i < 101; ++i) {
        trace.push_back(pressed(key::c, (i * 50 + 5) * ms));
        trace.push_back(released(key::c, (i * 50 + 10) * ms));
    }
    headless_game game{trace};
    game.run_steps(1);
    const std::uint32_t one_cut = game.pieces().used();
    ASSERT_GT(one_cut, 0U);
    game.run_steps(360);
    EXPECT_EQ(game.pieces().size(), 4U);
    EXPECT_EQ(game.pieces().used(), one_cut);
    EXPECT_EQ(game.pieces().peak(), one_cut);
}

} // namespace
