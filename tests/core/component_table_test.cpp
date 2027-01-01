#include "mz/core/arena.h"
#include "mz/core/component_table.h"
#include "mz/core/entity.h"
#include "mz/core/region.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::component_table;
using mz::core::entity;
using mz::core::entity_registry;
using mz::core::region;

constexpr std::size_t kib = std::size_t{1} << 10U;

arena make_arena(std::size_t size) {
    auto created = region::create("tablas", size);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

struct health {
    static constexpr std::string_view name = "vida";
    int m_points = 0;
};

// Lo que no puede ser un componente: sin nombre, o con algo que destruir.
struct nameless {
    int m_value = 0;
};
struct owner {
    static constexpr std::string_view name = "dueño";
    std::unique_ptr<int> m_value;
};
static_assert(mz::core::component<health>);
static_assert(!mz::core::component<nameless>);
static_assert(!mz::core::component<owner> && !owner::name.empty());

// Una copia tendría que pedir su propia memoria.
static_assert(!std::is_copy_constructible_v<component_table<health>>);

struct visit {
    entity m_entity;
    int m_points;
    bool operator==(const visit &) const = default;
};

std::vector<visit> walk(const component_table<health> &table) {
    std::vector<visit> visits;
    table.for_each([&](entity e, const health &h) {
        visits.push_back({.m_entity = e, .m_points = h.m_points});
    });
    return visits;
}

// Un registro con `count` entidades vivas y una tabla vacía.
class ComponentTableTest : public ::testing::Test {
protected:
    std::vector<entity> create(std::size_t count) {
        std::vector<entity> created;
        created.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            created.push_back(m_entities.create());
        }
        return created;
    }

    // 200: el mapa de bits ocupa cuatro palabras de 64, y la última queda a medias.
    static constexpr std::uint32_t capacity = 200;
    arena m_memory = make_arena(16 * kib);
    entity_registry m_entities{m_memory, capacity};
    component_table<health> m_table{m_memory, m_entities};
};

TEST_F(ComponentTableTest, StartsEmptyWithTheNameOfItsComponent) {
    EXPECT_EQ(m_table.size(), 0U);
    EXPECT_EQ(m_table.name(), "vida");
    EXPECT_TRUE(walk(m_table).empty());
}

TEST_F(ComponentTableTest, AddGivesTheComponentToThatEntityOnly) {
    const auto e = create(2);
    health &added = m_table.add(e[1], {.m_points = 7});
    EXPECT_EQ(added.m_points, 7);
    EXPECT_EQ(m_table.get(e[1]), &added);
    EXPECT_TRUE(m_table.contains(e[1]));
    EXPECT_FALSE(m_table.contains(e[0]));
    EXPECT_EQ(m_table.get(e[0]), nullptr);
    EXPECT_EQ(m_table.size(), 1U);
}

TEST_F(ComponentTableTest, GetWritesAndConstGetReads) {
    const auto e = create(2);
    m_table.add(e[0], {.m_points = 1});
    m_table.get(e[0])->m_points = 9;
    const component_table<health> &read_only = m_table;
    ASSERT_NE(read_only.get(e[0]), nullptr);
    EXPECT_EQ(read_only.get(e[0])->m_points, 9);
    EXPECT_EQ(read_only.get(e[1]), nullptr);
    static_assert(std::is_same_v<decltype(read_only.get(e[0])), const health *>);
}

TEST_F(ComponentTableTest, AtWritesAndConstAtReads) {
    const auto e = create(2);
    m_table.add(e[0], {.m_points = 3});
    m_table.add(e[1], {.m_points = 4});
    m_table.at(e[1]).m_points = 9;
    const auto &read_only = m_table;
    EXPECT_EQ(read_only.at(e[0]).m_points, 3);
    EXPECT_EQ(read_only.at(e[1]).m_points, 9);
}

// Lo que no nombra a una entidad con el componente no encuentra nada: el handle nulo, un
// índice fuera de la tabla, y el índice correcto con otra generación.
TEST_F(ComponentTableTest, OtherHandlesFindNothing) {
    const auto e = create(1);
    m_table.add(e[0], {.m_points = 1});
    EXPECT_EQ(m_table.get(entity{}), nullptr);
    EXPECT_EQ(m_table.get(entity{capacity, 1}), nullptr);
    EXPECT_EQ(m_table.get(entity{e[0].index(), e[0].generation() + 2}), nullptr);
}

TEST_F(ComponentTableTest, RemoveTakesTheComponentAway) {
    const auto e = create(1);
    m_table.add(e[0], {.m_points = 1});
    m_table.remove(e[0]);
    EXPECT_FALSE(m_table.contains(e[0]));
    EXPECT_EQ(m_table.size(), 0U);
    // Se puede volver a agregar.
    m_table.add(e[0], {.m_points = 2});
    EXPECT_EQ(m_table.get(e[0])->m_points, 2);
}

// El último ocupa el lugar del que se fue: el denso queda sin huecos y los demás no se mueven.
TEST_F(ComponentTableTest, RemoveMovesTheLastOneIntoTheHole) {
    const auto e = create(4);
    for (int i = 0; const entity each : e) {
        m_table.add(each, {.m_points = 10 * i++});
    }
    m_table.remove(e[1]);
    const auto owners = m_table.owners();
    EXPECT_EQ(std::vector<entity>(owners.begin(), owners.end()),
              (std::vector<entity>{e[0], e[3], e[2]}));
    EXPECT_EQ(m_table.get(e[0])->m_points, 0);
    EXPECT_EQ(m_table.get(e[2])->m_points, 20);
    EXPECT_EQ(m_table.get(e[3])->m_points, 30);
}

// El recorrido sigue el id, no el orden de las altas ni el del denso.
TEST_F(ComponentTableTest, ForEachGoesInIdOrder) {
    const auto e = create(4);
    m_table.add(e[3], {.m_points = 3});
    m_table.add(e[0], {.m_points = 0});
    m_table.add(e[2], {.m_points = 2});
    m_table.add(e[1], {.m_points = 1});
    m_table.remove(e[0]);
    EXPECT_EQ(walk(m_table), (std::vector<visit>{{.m_entity = e[1], .m_points = 1},
                                                 {.m_entity = e[2], .m_points = 2},
                                                 {.m_entity = e[3], .m_points = 3}}));
}

// Los bordes de las palabras de 64 bits del mapa, y la última entidad que cabe.
TEST_F(ComponentTableTest, ForEachCrossesTheWordsOfTheBitmap) {
    const auto e = create(capacity);
    const std::vector<std::size_t> chosen{0, 63, 64, 127, 128, 199};
    std::vector<visit> expected;
    for (const std::size_t i : chosen) {
        m_table.add(e[i], {.m_points = static_cast<int>(i)});
        expected.push_back({.m_entity = e[i], .m_points = static_cast<int>(i)});
    }
    EXPECT_EQ(walk(m_table), expected);
}

TEST_F(ComponentTableTest, ForEachCanWriteTheComponents) {
    const auto e = create(2);
    m_table.add(e[0], {.m_points = 1});
    m_table.add(e[1], {.m_points = 2});
    m_table.for_each([](entity, health &h) { h.m_points *= 10; });
    EXPECT_EQ(m_table.get(e[0])->m_points, 10);
    EXPECT_EQ(m_table.get(e[1])->m_points, 20);
}

// Cada tabla tiene lugar para todas las entidades: nunca se llena antes que el registro.
TEST_F(ComponentTableTest, HasRoomForEveryEntity) {
    for (const entity each : create(capacity)) {
        m_table.add(each, {});
    }
    EXPECT_EQ(m_table.size(), capacity);
}

class ComponentTableDeathTest : public ComponentTableTest {};

TEST_F(ComponentTableDeathTest, AddTwiceAborts) {
    const auto e = create(1);
    m_table.add(e[0], {});
    EXPECT_DEATH(m_table.add(e[0], {}), "tabla \"vida\": la entidad 0 ya tiene el componente");
}

TEST_F(ComponentTableDeathTest, AddToAnEntityThatIsNotAliveAborts) {
    EXPECT_DEATH(m_table.add(entity{}, {}), "tabla \"vida\": add a una entidad que no está viva");
}

TEST_F(ComponentTableDeathTest, RemoveWithoutTheComponentAborts) {
    const auto e = create(1);
    EXPECT_DEATH(m_table.remove(e[0]), "tabla \"vida\": la entidad 0 no tiene el componente");
}

TEST_F(ComponentTableDeathTest, AtWithoutTheComponentAborts) {
    const auto e = create(1);
    const auto &read_only = m_table;
    EXPECT_DEATH(static_cast<void>(m_table.at(e[0])),
                 "tabla \"vida\": at de la entidad 0, que no tiene el componente");
    EXPECT_DEATH(static_cast<void>(read_only.at(e[0])),
                 "tabla \"vida\": at de la entidad 0, que no tiene el componente");
}

// Solo Debug lo revisa: mientras se recorre, la tabla no puede cambiar.
#ifndef NDEBUG
TEST_F(ComponentTableDeathTest, AddingWhileWalkingAborts) {
    const auto e = create(2);
    m_table.add(e[0], {});
    EXPECT_DEATH(m_table.for_each([&](entity, health &) { m_table.add(e[1], {}); }),
                 "tabla \"vida\": cambió mientras se recorría");
}

// Quitar uno y agregar otro deja el mismo tamaño, y también se detecta.
TEST_F(ComponentTableDeathTest, RemovingAndAddingWhileWalkingAborts) {
    const auto e = create(2);
    m_table.add(e[0], {});
    EXPECT_DEATH(m_table.for_each([&](entity walked, health &) {
        m_table.remove(walked);
        m_table.add(e[1], {});
    }),
                 "tabla \"vida\": cambió mientras se recorría");
}
#endif

} // namespace
