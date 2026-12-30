#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/event_queue.h"
#include "mz/core/game_loop.h"
#include "mz/core/region.h"
#include "mz/core/transform.h"
#include "mz/core/world.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::event_queue;
using mz::core::game_loop;
using mz::core::previous_transform;
using mz::core::region;
using mz::core::simulation;
using mz::core::transform;

constexpr std::uint64_t ms = 1'000'000;
constexpr std::size_t kib = std::size_t{1} << 10U;

struct hit {
    static constexpr std::string_view name = "golpes";
    int m_force = 0;
};

region make_region(std::string_view name) {
    auto created = region::create(name, 16 * kib);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región \"{}\"", name);
    return std::move(created).value();
}

std::vector<int> forces(std::span<const hit> hits) {
    std::vector<int> result;
    result.reserve(hits.size());
    for (const hit &h : hits) {
        result.push_back(h.m_force);
    }
    return result;
}

TEST(EventQueueTest, ReadsInTheOrderOfEmission) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 4};
    hits.emit({.m_force = 30});
    hits.emit({.m_force = 10});
    hits.emit({.m_force = 20});
    EXPECT_EQ(forces(hits.read()), (std::vector<int>{30, 10, 20}));
}

TEST(EventQueueTest, WithoutEventsReadsNothing) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 4};
    EXPECT_TRUE(hits.read().empty());
}

// Leer no consume: el corte, el audio y los VFX leen los mismos eventos.
TEST(EventQueueTest, EveryReaderSeesTheSameEvents) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 4};
    hits.emit({.m_force = 1});
    hits.emit({.m_force = 2});
    const std::vector<int> first = forces(hits.read());
    EXPECT_EQ(first, (std::vector<int>{1, 2}));
    EXPECT_EQ(forces(hits.read()), first);
}

// Quien emite con las reglas del juego pregunta antes, y si no cabe, no emite.
TEST(EventQueueTest, FullTellsBeforeEmitting) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 2};
    EXPECT_FALSE(hits.full());
    hits.emit({.m_force = 1});
    EXPECT_FALSE(hits.full());
    hits.emit({.m_force = 2});
    EXPECT_TRUE(hits.full());
}

TEST(EventQueueTest, TakesItsWholeCapacityFromTheArena) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 4};
    EXPECT_EQ(memory.used(), 4 * sizeof(hit));
    hits.emit({.m_force = 1});
    EXPECT_EQ(memory.used(), 4 * sizeof(hit));
}

TEST(EventQueueDeathTest, EmittingWhenFullAbortsWithTheName) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 1};
    hits.emit({.m_force = 1});
    EXPECT_DEATH(hits.emit({.m_force = 2}), "\"golpes\" lleno.*capacidad 1");
}

// El sistema que emite corre después del que lee: su evento no lo vería nadie.
TEST(EventQueueDeathTest, EmittingAfterReadingAbortsWithTheName) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 4};
    static_cast<void>(hits.read());
    EXPECT_DEATH(hits.emit({.m_force = 1}), "cola \"golpes\": .*después de leerla");
}

// La cola dentro del game loop de verdad: un sistema emite y otro lee, en cada paso.
class EventQueueInTheLoopTest : public testing::Test {
protected:
    using test_world = mz::core::world<transform, previous_transform>;

    arena m_permanent{make_region("mundo")};
    test_world m_world{m_permanent, 8};
    game_loop m_loop{make_region("arena del paso"), make_region("arena del frame"), 0};
};

TEST_F(EventQueueInTheLoopTest, EveryStepStartsWithAnEmptyQueueAndItsMemoryBack) {
    std::vector<std::vector<int>> read_by_step;
    int step = 0;
    m_loop.run_frame(
        50 * ms, simulation::running, m_world,
        [&](arena &step_memory, std::uint64_t) {
            EXPECT_EQ(step_memory.used(), 0U);
            event_queue<hit> hits{step_memory, 4};
            // Solo emite en el primero: si algo pasara de un paso al siguiente, se leería.
            if (step == 0) {
                hits.emit({.m_force = 7});
            }
            read_by_step.push_back(forces(hits.read()));
            ++step;
        },
        [](arena &, float) {});
    EXPECT_EQ(read_by_step, (std::vector<std::vector<int>>{{7}, {}, {}}));
    EXPECT_EQ(m_loop.step_memory().used(), 0U);
    // Una sola cola a la vez, no las de los 3 pasos juntas.
    EXPECT_EQ(m_loop.step_memory().peak(), 4 * sizeof(hit));
}

// Un evento puede nombrar a una entidad que el mismo paso marcó para destruir: hasta que el paso
// termina, sus componentes se pueden leer.
struct farewell {
    static constexpr std::string_view name = "despedidas";
    entity m_who;
};

TEST_F(EventQueueInTheLoopTest, AnEventCanNameAnEntityMarkedInTheSameStep) {
    const entity doomed = m_world.entities().create();
    transform place;
    place.m_position.m_x = 3.0F;
    m_world.table<transform>().add(doomed, place);
    float seen_x = 0.0F;
    m_loop.run_frame(
        17 * ms, simulation::running, m_world,
        [&](arena &step_memory, std::uint64_t) {
            event_queue<farewell> farewells{step_memory, 1};
            m_world.entities().destroy_later(doomed);
            farewells.emit({.m_who = doomed});
            for (const farewell &f : farewells.read()) {
                seen_x = m_world.table<transform>().get(f.m_who)->m_position.m_x;
            }
        },
        [](arena &, float) {});
    EXPECT_FLOAT_EQ(seen_x, 3.0F);
    EXPECT_FALSE(m_world.entities().is_alive(doomed));
}

// Una corrida entera desde cero: 30 frames de duración despareja, con 0 a 2 pasos cada uno. Dos
// sistemas emiten a la misma cola, y uno depende del número de paso.
std::vector<int> run_and_record() {
    arena permanent{make_region("mundo")};
    mz::core::world<transform, previous_transform> world{permanent, 8};
    game_loop loop{make_region("arena del paso"), make_region("arena del frame"), 0};
    std::vector<int> read;
    int step = 0;
    std::uint64_t now = 0;
    for (std::uint64_t frame = 0; frame < 30; ++frame) {
        now += (5 + ((frame * 7) % 23)) * ms;
        loop.run_frame(
            now, simulation::running, world,
            [&](arena &step_memory, std::uint64_t) {
                event_queue<hit> hits{step_memory, 4};
                for (int i = 0; i < step % 3; ++i) {
                    hits.emit({.m_force = (step * 10) + i});
                }
                hits.emit({.m_force = -step});
                for (const hit &h : hits.read()) {
                    read.push_back(h.m_force);
                }
                ++step;
            },
            [](arena &, float) {});
    }
    return read;
}

TEST(EventQueueDeterminismTest, TwoRunsWithTheSameInputReadTheSameEvents) {
    const std::vector<int> first = run_and_record();
    EXPECT_GT(first.size(), 30U);
    EXPECT_EQ(first, run_and_record());
}

std::string listed(std::span<const hit> hits) {
    std::string text;
    for (const hit &h : hits) {
        text += std::format("{}{}", text.empty() ? "" : ", ", h.m_force);
    }
    return text;
}

TEST(EventQueueDiagramTest, WritesTheDiagramExample) {
    arena memory{make_region("arena del paso")};
    event_queue<hit> hits{memory, 4};
    const std::size_t used = memory.used();
    hits.emit({.m_force = 30});
    hits.emit({.m_force = 10});
    const std::string first = listed(hits.read());
    const std::string second = listed(hits.read());
    memory.reset();

    const std::string example = std::format(
        "# Generado por EventQueueDiagramTest.WritesTheDiagramExample\n"
        "# (tests/core/event_queue_test.cpp). No se edita a mano.\n"
        "example_event: \"dos golpes, de fuerza 30 y 10,\\nen ese orden\" {{class: example}}\n"
        "example_read: \"primer lector: {}\\nsegundo lector: {}\" {{class: example}}\n"
        "example_memory: \"4 golpes de {} bytes.\\ncon la cola: {} bytes ocupados\\n"
        "al terminar el paso: {}\" {{class: example}}\n",
        first, second, sizeof(hit), used, memory.used());
    mz::test::expect_diagram_example("colas-de-eventos.ejemplo.d2", example,
                                     MZ_DIAGRAM_EXAMPLES_DIR, MZ_DIAGRAMS_DIR);
}

} // namespace
