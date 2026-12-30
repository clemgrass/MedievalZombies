#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/region.h"
#include "mz/core/world.h"
#include "mz/test/diagram_example.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::region;
using mz::core::world;

constexpr std::size_t kib = std::size_t{1} << 10U;

arena make_arena(std::size_t size) {
    auto created = region::create("mundo", size);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

struct place {
    static constexpr std::string_view name = "lugar";
    int m_x = 0;
};
struct health {
    static constexpr std::string_view name = "vida";
    int m_points = 0;
};

using test_world = world<place, health>;

// Las tablas guardan la dirección del registro, que vive dentro del mundo.
static_assert(!std::is_copy_constructible_v<test_world>);
static_assert(!std::is_move_constructible_v<test_world>);

struct visit {
    entity m_entity;
    int m_x;
    bool operator==(const visit &) const = default;
};

std::vector<visit> walk_places(const test_world &w) {
    std::vector<visit> visits;
    w.table<place>().for_each(
        [&](entity e, const place &p) { visits.push_back({.m_entity = e, .m_x = p.m_x}); });
    return visits;
}

template <typename T> void shuffle(std::vector<T> &items, mz::test::property_rng &rng) {
    for (std::size_t i = items.size(); i > 1; --i) {
        std::swap(items[i - 1], items[rng.next_u32() % i]);
    }
}

TEST(WorldTest, EachComponentHasItsOwnTable) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    w.table<place>().add(e, {.m_x = 3});
    EXPECT_TRUE(w.table<place>().contains(e));
    EXPECT_FALSE(w.table<health>().contains(e));
    const test_world &read_only = w;
    EXPECT_EQ(read_only.table<place>().get(e)->m_x, 3);
    EXPECT_TRUE(read_only.entities().is_alive(e));
}

// Destruir saca a la entidad de las tablas donde estaba, y a las demás no les pasa nada.
TEST(WorldTest, DestroyTakesTheEntityOutOfEveryTable) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity gone = w.entities().create();
    const entity stays = w.entities().create();
    w.table<place>().add(gone, {});
    w.table<health>().add(gone, {});
    w.table<place>().add(stays, {.m_x = 5});
    w.destroy(gone);

    EXPECT_FALSE(w.entities().is_alive(gone));
    EXPECT_EQ(w.table<place>().get(gone), nullptr);
    EXPECT_EQ(w.table<health>().size(), 0U);
    EXPECT_EQ(walk_places(w), (std::vector<visit>{{.m_entity = stays, .m_x = 5}}));
}

TEST(WorldTest, DestroyAnEntityWithoutComponents) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    w.destroy(e);
    EXPECT_FALSE(w.entities().is_alive(e));
    EXPECT_EQ(w.entities().size(), 0U);
    EXPECT_EQ(w.entities().peak(), 1U);
}

// La entidad nueva reusa el índice, pero el handle viejo no llega a sus componentes.
TEST(WorldTest, AnOldHandleDoesNotReachTheEntityThatReusesItsIndex) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity old = w.entities().create();
    w.table<place>().add(old, {.m_x = 1});
    w.destroy(old);
    const entity reused = w.entities().create();
    ASSERT_EQ(reused.index(), old.index());
    w.table<place>().add(reused, {.m_x = 2});

    EXPECT_FALSE(w.entities().is_alive(old));
    EXPECT_EQ(w.table<place>().get(old), nullptr);
    EXPECT_EQ(w.table<place>().get(reused)->m_x, 2);
}

// Todo se reserva al iniciar: después, ni crear, ni agregar, ni destruir le piden a la arena.
TEST(WorldTest, NeverAllocatesAfterCreation) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 16};
    const std::size_t after_creation = memory.used();
    for (int round = 0; round < 3; ++round) {
        std::vector<entity> live;
        for (std::uint32_t i = 0; i < w.entities().capacity(); ++i) {
            live.push_back(w.entities().create());
            w.table<place>().add(live.back(), {});
            w.table<health>().add(live.back(), {});
        }
        for (const entity e : live) {
            w.destroy(e);
        }
    }
    EXPECT_EQ(memory.used(), after_creation);
}

TEST(WorldDeathTest, DestroyTwiceAborts) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    w.destroy(e);
    EXPECT_DEATH(w.destroy(e), "\"entidades\": destroy de un handle que no está vivo");
}

// Una entidad muerta no recibe componentes, aunque el sistema solo tenga su tabla.
TEST(WorldDeathTest, AddToADestroyedEntityAborts) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    w.destroy(e);
    EXPECT_DEATH(w.table<place>().add(e, {}), "tabla \"lugar\": add a una entidad que no está");
}

// Una historia al azar que siempre termina en el mismo estado: viven `survivors`, y el
// componente de cada una vale su índice.
void run_history(test_world &w, const std::vector<entity> &created,
                 const std::vector<entity> &survivors, mz::test::property_rng &rng) {
    auto &places = w.table<place>();
    // Altas y bajas del componente, en desorden y repetidas.
    for (std::size_t i = 0; i < 4 * created.size(); ++i) {
        const entity e = created[rng.next_u32() % created.size()];
        if (places.contains(e)) {
            places.remove(e);
        } else {
            places.add(e, {.m_x = -1});
        }
    }
    std::vector<entity> order = created;
    shuffle(order, rng);
    for (const entity e : order) {
        if (std::ranges::find(survivors, e) == survivors.end()) {
            w.destroy(e);
            continue;
        }
        if (!places.contains(e)) {
            places.add(e, {});
        }
        places.get(e)->m_x = static_cast<int>(e.index());
    }
}

// El criterio del ticket: lo que se recorre depende de qué entidades hay, no de cómo se
// llegó a ellas.
TEST(WorldProperty, DifferentHistoriesWithTheSameEntitiesWalkTheSame) {
    mz::test::property_rng rng;
    arena memory = make_arena(32 * kib);
    constexpr std::uint32_t capacity = 150;
    int different_dense_orders = 0;
    for (int round = 0; round < 200; ++round) {
        memory.reset();
        test_world a{memory, capacity};
        test_world b{memory, capacity};
        std::vector<entity> created;
        const std::uint32_t count = 1 + (rng.next_u32() % capacity);
        for (std::uint32_t i = 0; i < count; ++i) {
            created.push_back(a.entities().create());
            ASSERT_EQ(b.entities().create(), created.back());
        }
        std::vector<entity> survivors;
        std::vector<visit> expected;
        for (const entity e : created) {
            if (rng.next_u32() % 2U == 0U) {
                survivors.push_back(e);
                expected.push_back({.m_entity = e, .m_x = static_cast<int>(e.index())});
            }
        }
        run_history(a, created, survivors, rng);
        run_history(b, created, survivors, rng);

        ASSERT_EQ(walk_places(a), expected) << "ronda " << round;
        ASSERT_EQ(walk_places(b), expected) << "ronda " << round;
        if (!std::ranges::equal(a.table<place>().owners(), b.table<place>().owners())) {
            ++different_dense_orders;
        }
    }
    // Las historias de verdad dejaron el denso en otro orden: si no, el test no probaría nada.
    EXPECT_GT(different_dense_orders, 100);
}

// Crear, destruir, agregar y quitar al azar, contra un std::map ordenado por índice.
TEST(WorldProperty, BehavesLikeASortedMap) {
    mz::test::property_rng rng;
    arena memory = make_arena(8 * kib);
    // Más de una palabra del mapa de bits, y chico para reusar índices muchas veces.
    constexpr std::uint32_t capacity = 70;
    test_world w{memory, capacity};
    auto &places = w.table<place>();

    std::vector<entity> live;
    std::vector<entity> dead;
    std::map<std::uint32_t, visit> model;
    for (int step = 0; step < 1500; ++step) {
        const std::uint32_t action = rng.next_u32() % 4U;
        if (action == 0U && live.size() < capacity) {
            live.push_back(w.entities().create());
        } else if (action == 1U && !live.empty()) {
            const std::size_t victim = rng.next_u32() % live.size();
            w.destroy(live[victim]);
            model.erase(live[victim].index());
            dead.push_back(live[victim]);
            live.erase(live.begin() + static_cast<std::ptrdiff_t>(victim));
        } else if (!live.empty()) {
            const entity e = live[rng.next_u32() % live.size()];
            if (model.erase(e.index()) != 0) {
                places.remove(e);
            } else {
                places.add(e, {.m_x = step});
                model.emplace(e.index(), visit{.m_entity = e, .m_x = step});
            }
        }

        std::vector<visit> expected;
        expected.reserve(model.size());
        for (const auto &[index, v] : model) {
            expected.push_back(v);
        }
        ASSERT_EQ(walk_places(w), expected) << "paso " << step;
        ASSERT_EQ(places.size(), model.size()) << "paso " << step;
        ASSERT_EQ(w.entities().size(), live.size()) << "paso " << step;
        for (const entity old : dead) {
            ASSERT_FALSE(w.entities().is_alive(old)) << "paso " << step;
            ASSERT_FALSE(places.contains(old)) << "paso " << step;
        }
    }
}

// --- El ejemplo del diagrama (docs/core/diagramas/ecs.d2) ---

std::string indices(const std::vector<visit> &visits) {
    std::string text;
    for (const visit &v : visits) {
        text += std::format("{}{}", text.empty() ? "" : ", ", v.m_entity.index());
    }
    return text;
}

// El denso de una tabla, posición por posición: qué entidad está en cada una.
std::string dense(const test_world &w) {
    std::string text;
    for (const entity e : w.table<place>().owners()) {
        text += std::format("[{}]", e.index());
    }
    return text;
}

// Para cada índice de entidad, en qué posición del denso está su componente.
std::string sparse(const test_world &w, std::uint32_t count) {
    std::vector<std::string> positions(count, "-");
    for (std::size_t position = 0; const entity e : w.table<place>().owners()) {
        positions[e.index()] = std::format("{}", position++);
    }
    std::string text;
    for (const std::string &position : positions) {
        text += std::format("[{}]", position);
    }
    return text;
}

// Cinco entidades, cuatro con un lugar, y se destruye una del medio.
TEST(EcsDiagramTest, WritesTheDiagramExample) {
    arena memory = make_arena(4 * kib);
    constexpr std::uint32_t count = 5;
    test_world w{memory, 8};
    std::vector<entity> e;
    e.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        e.push_back(w.entities().create());
    }
    for (const std::size_t i : {0U, 1U, 3U, 4U}) {
        w.table<place>().add(e[i], {});
    }
    const std::string dense_before = dense(w);
    const std::string sparse_before = sparse(w, count);
    const std::string walk_before = indices(walk_places(w));
    w.destroy(e[1]);
    const entity reused = w.entities().create();

    const std::string example = std::format(
        "# Generado por EcsDiagramTest.WritesTheDiagramExample\n"
        "# (tests/core/world_test.cpp). No se edita a mano.\n"
        "example_entity: \"entidades 0 a 4;\\nse destruye la {} (generación {}).\\n"
        "La siguiente reusa el índice {}\\ncon la generación {}\" {{class: example}}\n"
        "example_sparse: \"antes: {}\\ndespués: {}\" {{class: example}}\n"
        "example_dense: \"antes: {}\\ndespués: {}\" {{class: example}}\n"
        "example_walk: \"antes: {}\\ndespués: {}\" {{class: example}}\n",
        e[1].index(), e[1].generation(), reused.index(), reused.generation(), sparse_before,
        sparse(w, count), dense_before, dense(w), walk_before, indices(walk_places(w)));
    mz::test::expect_diagram_example("ecs.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
