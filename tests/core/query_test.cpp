#include "mz/core/arena.h"
#include "mz/core/component_table.h"
#include "mz/core/entity.h"
#include "mz/core/query.h"
#include "mz/core/region.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::component_table;
using mz::core::entity;
using mz::core::entity_registry;
using mz::core::query;
using mz::core::region;

constexpr std::size_t kib = std::size_t{1} << 10U;

arena make_arena(std::size_t size) {
    auto created = region::create("consultas", size);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

struct place {
    static constexpr std::string_view name = "lugar";
    int m_x = 0;
};
struct speed {
    static constexpr std::string_view name = "velocidad";
    int m_x = 0;
};
struct health {
    static constexpr std::string_view name = "vida";
    int m_points = 0;
};

// Una consulta es de dos tablas o más, const o no, y de nada más.
template <typename... Tables>
concept can_query = requires(Tables &...tables) { query(tables...); };
static_assert(can_query<component_table<place>, const component_table<speed>>);
static_assert(!can_query<component_table<place>>);
static_assert(!can_query<component_table<place>, entity_registry>);

// Un registro con 200 entidades vivas (cuatro palabras del mapa de bits, la última a medias) y
// tres tablas vacías.
class QueryTest : public ::testing::Test {
protected:
    QueryTest() {
        for (std::uint32_t i = 0; i < capacity; ++i) {
            m_e.push_back(m_entities.create());
        }
    }

    std::vector<entity> pairs() {
        std::vector<entity> found;
        query(m_places, m_speeds).for_each([&](entity e, place &, speed &) { found.push_back(e); });
        return found;
    }

    static constexpr std::uint32_t capacity = 200;
    arena m_memory = make_arena(32 * kib);
    entity_registry m_entities{m_memory, capacity};
    component_table<place> m_places{m_memory, m_entities};
    component_table<speed> m_speeds{m_memory, m_entities};
    component_table<health> m_healths{m_memory, m_entities};
    std::vector<entity> m_e;
};

// Las altas van en desorden, y en cada tabla distinto: el resultado sale en orden de id, y cada
// componente es el de su entidad.
TEST_F(QueryTest, TwoComponentsGiveTheEntitiesThatHaveBothInIdOrder) {
    for (const std::size_t i : {199U, 64U, 3U, 63U, 7U}) {
        m_places.add(m_e[i], {.m_x = static_cast<int>(i)});
    }
    for (const std::size_t i : {63U, 199U, 8U, 64U, 3U, 130U}) {
        m_speeds.add(m_e[i], {.m_x = static_cast<int>(1000 + i)});
    }
    std::vector<entity> found;
    query(m_places, m_speeds).for_each([&](entity e, const place &p, const speed &s) {
        found.push_back(e);
        EXPECT_EQ(p.m_x, static_cast<int>(e.index()));
        EXPECT_EQ(s.m_x, static_cast<int>(1000 + e.index()));
    });
    EXPECT_EQ(found, (std::vector<entity>{m_e[3], m_e[63], m_e[64], m_e[199]}));
}

TEST_F(QueryTest, ThreeComponentsGiveTheEntitiesThatHaveAll) {
    for (const std::size_t i : {9U, 2U, 100U, 5U}) {
        m_places.add(m_e[i], {.m_x = static_cast<int>(i)});
    }
    for (const std::size_t i : {100U, 9U, 2U}) {
        m_speeds.add(m_e[i], {});
    }
    for (const std::size_t i : {5U, 100U, 2U}) {
        m_healths.add(m_e[i], {.m_points = static_cast<int>(10 * i)});
    }
    std::vector<entity> found;
    query(m_places, m_speeds, m_healths)
        .for_each([&](entity e, const place &p, const speed &, const health &h) {
            found.push_back(e);
            EXPECT_EQ(h.m_points, 10 * p.m_x);
        });
    EXPECT_EQ(found, (std::vector<entity>{m_e[2], m_e[100]}));
}

TEST_F(QueryTest, WithoutEntitiesInCommonFindsNothing) {
    EXPECT_TRUE(pairs().empty());
    m_places.add(m_e[1], {});
    m_speeds.add(m_e[2], {});
    EXPECT_TRUE(pairs().empty());
}

// La firma del sistema dice qué lee y qué escribe: una tabla const da componentes const.
TEST_F(QueryTest, AConstTableIsReadAndTheOtherIsWritten) {
    m_places.add(m_e[4], {.m_x = 10});
    m_speeds.add(m_e[4], {.m_x = 3});
    query(m_places, std::as_const(m_speeds)).for_each([](entity, auto &p, auto &s) {
        static_assert(std::is_same_v<decltype(p), place &>);
        static_assert(std::is_same_v<decltype(s), const speed &>);
        p.m_x += s.m_x;
    });
    EXPECT_EQ(m_places.get(m_e[4])->m_x, 13);
}

TEST_F(QueryTest, SkipsTheMarkedEntities) {
    for (const std::size_t i : {1U, 2U, 3U, 150U}) {
        m_places.add(m_e[i], {});
        m_speeds.add(m_e[i], {});
    }
    m_entities.destroy_later(m_e[1]);
    std::vector<entity> found;
    query(m_places, m_speeds).for_each([&](entity e, place &, speed &) {
        found.push_back(e);
        m_entities.destroy_later(m_e[3]);
    });
    EXPECT_EQ(found, (std::vector<entity>{m_e[2], m_e[150]}));
}

// Lo que no está en la consulta sí puede cambiar: quedar sin vida agrega un componente.
TEST_F(QueryTest, OtherTablesCanChangeWhileWalking) {
    m_places.add(m_e[1], {});
    m_speeds.add(m_e[1], {});
    query(m_places, m_speeds).for_each([&](entity e, place &, speed &) { m_healths.add(e, {}); });
    EXPECT_TRUE(m_healths.contains(m_e[1]));
}

// Contra la definición: las entidades que están en las tres tablas y no están marcadas,
// mirando una por una.
TEST(QueryProperty, FindsWhatLookingAtEveryEntityFinds) {
    mz::test::property_rng rng;
    arena memory = make_arena(32 * kib);
    std::size_t total_found = 0;
    for (int round = 0; round < 300; ++round) {
        memory.reset();
        const std::uint32_t capacity = 1 + (rng.next_u32() % 200U);
        entity_registry entities{memory, capacity};
        component_table<place> places{memory, entities};
        component_table<speed> speeds{memory, entities};
        component_table<health> healths{memory, entities};
        std::vector<entity> created;
        created.reserve(capacity);
        for (std::uint32_t i = 0; i < capacity; ++i) {
            created.push_back(entities.create());
        }
        // Altas y bajas en desorden, para que cada denso quede en su propio orden.
        const auto toggle = [&](auto &table, entity e) {
            if (table.contains(e)) {
                table.remove(e);
            } else {
                table.add(e, {static_cast<int>(e.index())});
            }
        };
        for (std::uint32_t i = 0; i < 3 * capacity; ++i) {
            toggle(places, created[rng.next_u32() % capacity]);
            toggle(speeds, created[rng.next_u32() % capacity]);
            toggle(healths, created[rng.next_u32() % capacity]);
        }
        for (std::uint32_t i = 0; i < capacity / 8; ++i) {
            entities.destroy_later(created[rng.next_u32() % capacity]);
        }

        std::vector<entity> expected_two;
        std::vector<entity> expected_three;
        for (const entity e : created) {
            if (places.contains(e) && speeds.contains(e) && !entities.is_marked(e)) {
                expected_two.push_back(e);
                if (healths.contains(e)) {
                    expected_three.push_back(e);
                }
            }
        }
        std::vector<entity> two;
        query(places, speeds).for_each([&](entity e, const place &p, const speed &s) {
            two.push_back(e);
            EXPECT_EQ(p.m_x, static_cast<int>(e.index()));
            EXPECT_EQ(s.m_x, static_cast<int>(e.index()));
        });
        std::vector<entity> three;
        query(healths, places, speeds)
            .for_each([&](entity e, const health &h, const place &, const speed &) {
                three.push_back(e);
                EXPECT_EQ(h.m_points, static_cast<int>(e.index()));
            });
        ASSERT_EQ(two, expected_two) << "ronda " << round;
        ASSERT_EQ(three, expected_three) << "ronda " << round;
        total_found += three.size();
    }
    // Si nunca hubiera coincidencias, el test no probaría nada.
    EXPECT_GT(total_found, 300U);
}

class QueryDeathTest : public QueryTest {};

// El índice 3 de un registro no es la entidad 3 del otro.
TEST_F(QueryDeathTest, TablesOfDifferentRegistriesAbort) {
    const entity_registry others{m_memory, 8};
    component_table<speed> speeds{m_memory, others};
    EXPECT_DEATH((void)query(m_places, speeds),
                 "tabla \"velocidad\": es de otro registro que \"lugar\"");
}

// Solo Debug lo revisa: mientras se recorre, ninguna tabla de la consulta puede cambiar.
#ifndef NDEBUG
TEST_F(QueryDeathTest, ChangingAnyOfItsTablesWhileWalkingAborts) {
    m_places.add(m_e[1], {});
    m_speeds.add(m_e[1], {});
    EXPECT_DEATH(query(m_places, m_speeds).for_each([&](entity, place &, speed &) {
        m_places.add(m_e[2], {});
    }),
                 "tabla \"lugar\": cambió mientras se recorría");
    EXPECT_DEATH(
        query(m_places, m_speeds).for_each([&](entity e, place &, speed &) { m_speeds.remove(e); }),
        "tabla \"velocidad\": cambió mientras se recorría");
}
#endif

} // namespace
