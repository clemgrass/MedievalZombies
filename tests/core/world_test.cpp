#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/query.h"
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

// Para los tests que miran qué deja una destrucción, no cuándo ocurre.
void destroy_now(test_world &w, entity e) {
    w.entities().destroy_later(e);
    w.destroy_marked();
}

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
    destroy_now(w, gone);

    EXPECT_FALSE(w.entities().is_alive(gone));
    EXPECT_EQ(w.table<place>().get(gone), nullptr);
    EXPECT_EQ(w.table<health>().size(), 0U);
    EXPECT_EQ(walk_places(w), (std::vector<visit>{{.m_entity = stays, .m_x = 5}}));
}

TEST(WorldTest, DestroyAnEntityWithoutComponents) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    destroy_now(w, e);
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
    destroy_now(w, old);
    const entity reused = w.entities().create();
    ASSERT_EQ(reused.index(), old.index());
    w.table<place>().add(reused, {.m_x = 2});

    EXPECT_FALSE(w.entities().is_alive(old));
    EXPECT_EQ(w.table<place>().get(old), nullptr);
    EXPECT_EQ(w.table<place>().get(reused)->m_x, 2);
}

// El criterio del ticket: destruir durante un recorrido no lo rompe, y al final del paso la
// entidad ya no existe.
TEST(WorldTest, DestroyingWhileWalkingWaitsForTheEndOfTheStep) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    std::vector<entity> e;
    for (int i = 0; i < 4; ++i) {
        e.push_back(w.entities().create());
        w.table<place>().add(e.back(), {.m_x = i});
    }
    std::vector<int> visited;
    w.table<place>().for_each([&](entity walked, place &p) {
        w.entities().destroy_later(walked);
        visited.push_back(p.m_x); // la referencia sigue valiendo después de marcarla
    });
    EXPECT_EQ(visited, (std::vector<int>{0, 1, 2, 3}));
    EXPECT_EQ(w.entities().size(), 4U);

    w.destroy_marked();
    EXPECT_EQ(w.entities().size(), 0U);
    EXPECT_EQ(w.table<place>().size(), 0U);
    for (const entity each : e) {
        EXPECT_FALSE(w.entities().is_alive(each));
        EXPECT_FALSE(w.entities().is_marked(each));
    }
}

// Los recorridos la saltan desde que se marca, también si la marca otra entidad de la misma
// palabra del mapa de bits. Quien tiene su handle todavía llega a sus componentes.
TEST(WorldTest, AMarkedEntityLeavesTheWalksButKeepsItsComponents) {
    arena memory = make_arena(8 * kib);
    test_world w{memory, 70};
    std::vector<entity> e;
    for (int i = 0; i < 70; ++i) {
        e.push_back(w.entities().create());
        w.table<place>().add(e.back(), {.m_x = i});
    }
    std::vector<int> visited;
    w.table<place>().for_each([&](entity walked, const place &p) {
        visited.push_back(p.m_x);
        if (walked == e[2]) {
            w.entities().destroy_later(e[0]); // ya pasó
            w.entities().destroy_later(e[3]); // la siguiente
            for (std::size_t i = 5; i < e.size(); ++i) {
                w.entities().destroy_later(e[i]); // cruza a la segunda palabra
            }
        }
    });
    EXPECT_EQ(visited, (std::vector<int>{0, 1, 2, 4}));
    EXPECT_EQ(walk_places(w), (std::vector<visit>{{.m_entity = e[1], .m_x = 1},
                                                  {.m_entity = e[2], .m_x = 2},
                                                  {.m_entity = e[4], .m_x = 4}}));
    ASSERT_NE(w.table<place>().get(e[3]), nullptr);
    EXPECT_EQ(w.table<place>().get(e[3])->m_x, 3);
}

// Dos sistemas pueden decidir lo mismo en un paso: el zombie que se corta también se quedó sin
// vida.
TEST(WorldTest, MarkingTwiceInAStepDestroysOnce) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    const entity stays = w.entities().create();
    w.table<place>().add(e, {});
    w.entities().destroy_later(e);
    w.entities().destroy_later(e);
    w.destroy_marked();
    EXPECT_FALSE(w.entities().is_alive(e));
    EXPECT_TRUE(w.entities().is_alive(stays));
    EXPECT_EQ(w.entities().size(), 1U);
}

TEST(WorldTest, DestroyMarkedWithoutMarksDoesNothing) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    w.table<place>().add(e, {.m_x = 1});
    w.destroy_marked();
    EXPECT_EQ(walk_places(w), (std::vector<visit>{{.m_entity = e, .m_x = 1}}));
}

// El índice reusado empieza sin la marca de su dueño anterior.
TEST(WorldTest, TheEntityThatReusesTheIndexIsNotMarked) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity old = w.entities().create();
    destroy_now(w, old);
    const entity reused = w.entities().create();
    ASSERT_EQ(reused.index(), old.index());
    EXPECT_FALSE(w.entities().is_marked(reused));
    w.destroy_marked();
    EXPECT_TRUE(w.entities().is_alive(reused));
}

// Se destruye en orden de id, no en el de las marcas. Se nota después: el registro reusa
// primero el último índice liberado, así que las entidades nuevas reciben los mismos índices
// sin importar qué sistema marcó primero.
TEST(WorldTest, DestroyMarkedGoesInIdOrder) {
    arena memory = make_arena(16 * kib);
    const std::vector<std::size_t> ascending{1, 5, 64, 69};
    for (const std::vector<std::size_t> &order :
         {ascending, std::vector<std::size_t>{64, 1, 69, 5}}) {
        memory.reset();
        test_world w{memory, 70};
        std::vector<entity> e;
        e.reserve(70);
        for (int i = 0; i < 70; ++i) {
            e.push_back(w.entities().create());
        }
        for (const std::size_t i : order) {
            w.entities().destroy_later(e[i]);
        }
        w.destroy_marked();
        std::vector<std::size_t> reused;
        reused.reserve(order.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            reused.push_back(w.entities().create().index());
        }
        EXPECT_EQ(reused, (std::vector<std::size_t>{69, 64, 5, 1}));
    }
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
            destroy_now(w, e);
        }
    }
    EXPECT_EQ(memory.used(), after_creation);
}

TEST(WorldDeathTest, MarkingAnEntityFromAnEarlierStepAborts) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    destroy_now(w, e);
    EXPECT_DEATH(w.entities().destroy_later(e), "destroy_later de una entidad que no está viva");
}

// Una entidad muerta no recibe componentes, aunque el sistema solo tenga su tabla.
TEST(WorldDeathTest, AddToADestroyedEntityAborts) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 8};
    const entity e = w.entities().create();
    destroy_now(w, e);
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
            destroy_now(w, e);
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
            destroy_now(w, live[victim]);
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

// Las entidades que tienen los dos componentes.
std::vector<visit> walk_both(const test_world &w) {
    std::vector<visit> visits;
    query(w.table<place>(), w.table<health>())
        .for_each([&](entity e, const place &p, const health &) {
            visits.push_back({.m_entity = e, .m_x = p.m_x});
        });
    return visits;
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
    w.table<health>().add(e[1], {});
    w.table<health>().add(e[3], {});
    const std::string dense_before = dense(w);
    const std::string sparse_before = sparse(w, count);
    const std::string walk_before = indices(walk_places(w));
    const std::string query_before = indices(walk_both(w));
    w.entities().destroy_later(e[1]);
    const std::string dense_marked = dense(w);
    const std::string sparse_marked = sparse(w, count);
    const std::string walk_marked = indices(walk_places(w));
    const std::string query_marked = indices(walk_both(w));
    w.destroy_marked();
    const entity reused = w.entities().create();

    // Los tres momentos: al empezar, con la entidad marcada, y al terminar el paso.
    const std::string example = std::format(
        "# Generado por EcsDiagramTest.WritesTheDiagramExample\n"
        "# (tests/core/world_test.cpp). No se edita a mano.\n"
        "example_entity: \"entidades 0 a 4;\\nse destruye la {} (generación {}).\\n"
        "La siguiente reusa el índice {}\\ncon la generación {}\" {{class: example}}\n"
        "example_sparse: \"antes: {}\\nmarcada: {}\\ndespués: {}\" {{class: example}}\n"
        "example_dense: \"antes: {}\\nmarcada: {}\\ndespués: {}\" {{class: example}}\n"
        "example_walk: \"antes: {}\\nmarcada: {}\\ndespués: {}\" {{class: example}}\n"
        "example_query: \"la 1 y la 3 tienen otro componente.\\n"
        "antes: {}\\nmarcada: {}\\ndespués: {}\" {{class: example}}\n",
        e[1].index(), e[1].generation(), reused.index(), reused.generation(), sparse_before,
        sparse_marked, sparse(w, count), dense_before, dense_marked, dense(w), walk_before,
        walk_marked, indices(walk_places(w)), query_before, query_marked, indices(walk_both(w)));
    mz::test::expect_diagram_example("ecs.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
