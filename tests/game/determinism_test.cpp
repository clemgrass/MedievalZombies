// La misma traza de input da la misma partida: el mismo hash del estado en cada paso, y los mismos
// pedazos byte a byte. Es lo que hace posible grabar una partida y volver a correrla.

#include "headless_game.h"

#include "mz/platform/event.h"
#include "mz/platform/key.h"
#include "mz/slicing/piece_store.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <set>
#include <span>
#include <vector>

namespace {

using mz::platform::event;
using mz::platform::key;
using mz::slicing::piece_geometry;
using mz::slicing::piece_store;
using mz::test::headless_game;
using mz::test::ms;
using mz::test::pressed;
using mz::test::released;
using mz::test::second_ns;

constexpr std::uint64_t steps = 180;

// Cortar, reponer y volver a cortar, con dos toques dentro de un mismo paso y otras teclas en
// medio.
std::vector<event> played() {
    return {pressed(key::w, 90 * ms),   pressed(key::c, 201 * ms),   released(key::c, 260 * ms),
            released(key::w, 700 * ms), pressed(key::c, 1003 * ms),  released(key::c, 1005 * ms),
            pressed(key::c, 1007 * ms), released(key::c, 1011 * ms), pressed(key::c, 1450 * ms),
            released(key::c, 1500 * ms)};
}

template <typename T> bool same_bytes(std::span<const T> a, std::span<const T> b) {
    return a.size() == b.size() &&
           (a.empty() || std::memcmp(a.data(), b.data(), a.size_bytes()) == 0);
}

// El hash guarda el handle de cada pedazo, no sus vértices: se comparan aparte.
void expect_same_pieces(const piece_store &a, const piece_store &b) {
    ASSERT_EQ(a.capacity(), b.capacity());
    for (std::uint32_t i = 0; i < a.capacity(); ++i) {
        ASSERT_EQ(a.handle_at(i), b.handle_at(i));
        if (a.handle_at(i).is_null()) {
            continue;
        }
        const piece_geometry &left = *a.get(a.handle_at(i));
        const piece_geometry &right = *b.get(b.handle_at(i));
        EXPECT_TRUE(same_bytes(left.m_vertices, right.m_vertices));
        EXPECT_TRUE(same_bytes(left.m_model_indices, right.m_model_indices));
        EXPECT_TRUE(same_bytes(left.m_indices, right.m_indices));
    }
}

TEST(DeterminismTest, TheSameTraceGivesTheSameGame) {
    headless_game first{played()};
    headless_game second{played()};
    first.run_steps(steps);
    second.run_steps(steps);

    ASSERT_EQ(first.hashes().size(), steps);
    EXPECT_EQ(first.hashes(), second.hashes());
    EXPECT_EQ(first.pieces().size(), 4U);
    expect_same_pieces(first.pieces(), second.pieces());
    // Si el estado no cambiara, los hashes serían iguales sin probar nada.
    const std::set<std::uint64_t> different(first.hashes().begin(), first.hashes().end());
    EXPECT_GT(different.size(), 60U);
}

// El render va a otro ritmo que la simulación, y no la cambia. A 10 FPS cada frame corre 6 pasos;
// con más de 8 el loop descarta tiempo, y ahí sí sería otra partida.
TEST(DeterminismTest, TheFrameRateDoesNotChangeTheGame) {
    headless_game reference{played()};
    reference.run_steps(steps);
    for (const std::uint64_t fps : {std::uint64_t{30}, std::uint64_t{144}, std::uint64_t{10}}) {
        SCOPED_TRACE(fps);
        headless_game other{played()};
        for (std::uint64_t frame = 1; other.hashes().size() < steps; ++frame) {
            other.frame(frame * second_ns / fps);
        }
        for (std::uint64_t step = 0; step < steps; ++step) {
            ASSERT_EQ(other.hashes()[step], reference.hashes()[step]) << "paso " << step;
        }
    }
}

TEST(DeterminismTest, AnotherTraceGivesAnotherGame) {
    headless_game cut{played()};
    headless_game idle;
    cut.run_steps(steps);
    idle.run_steps(steps);
    // Iguales hasta el primer corte, que cae en el paso 12 (de 200 a 216,7 ms).
    for (std::uint64_t step = 0; step <= 12; ++step) {
        ASSERT_EQ(cut.hashes()[step], idle.hashes()[step]) << "paso " << step;
    }
    EXPECT_NE(cut.hashes()[13], idle.hashes()[13]);
}

} // namespace
