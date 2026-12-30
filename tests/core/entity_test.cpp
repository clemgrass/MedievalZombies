#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/region.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <type_traits>
#include <utility>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::entity_registry;
using mz::core::region;

constexpr std::size_t kib = std::size_t{1} << 10U;

arena make_arena() {
    auto created = region::create("entidades", 4 * kib);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

// Las tablas guardan la dirección de su registro: si se moviera, apuntarían al viejo.
static_assert(!std::is_copy_constructible_v<entity_registry>);
static_assert(!std::is_move_constructible_v<entity_registry>);

TEST(EntityRegistryTest, StartsEmptyWithItsCapacity) {
    arena memory = make_arena();
    const entity_registry entities{memory, 8};
    EXPECT_EQ(entities.size(), 0U);
    EXPECT_EQ(entities.peak(), 0U);
    EXPECT_EQ(entities.capacity(), 8U);
}

TEST(EntityRegistryTest, CreateGivesDifferentLiveEntities) {
    arena memory = make_arena();
    entity_registry entities{memory, 8};
    const entity a = entities.create();
    const entity b = entities.create();
    EXPECT_NE(a, b);
    EXPECT_TRUE(entities.is_alive(a));
    EXPECT_TRUE(entities.is_alive(b));
    EXPECT_EQ(entities.size(), 2U);
    EXPECT_EQ(entities.peak(), 2U);
}

TEST(EntityRegistryTest, HandlesItDidNotGiveAreNotAlive) {
    arena memory = make_arena();
    entity_registry entities{memory, 2};
    const entity e = entities.create();
    EXPECT_FALSE(entities.is_alive(entity{}));
    EXPECT_FALSE(entities.is_alive(entity{2, e.generation()}));
    EXPECT_FALSE(entities.is_alive(entity{e.index(), e.generation() + 2}));
}

// Marcar no destruye: hasta el final del paso, la entidad vive y su índice no se reusa.
TEST(EntityRegistryTest, DestroyLaterOnlyMarks) {
    arena memory = make_arena();
    entity_registry entities{memory, 8};
    const entity marked = entities.create();
    const entity other = entities.create();
    entities.destroy_later(marked);
    EXPECT_TRUE(entities.is_marked(marked));
    EXPECT_FALSE(entities.is_marked(other));
    EXPECT_TRUE(entities.is_alive(marked));
    EXPECT_EQ(entities.size(), 2U);
    EXPECT_NE(entities.create().index(), marked.index());
}

// La marca es de la entidad, no de su índice.
TEST(EntityRegistryTest, HandlesItDidNotGiveAreNotMarked) {
    arena memory = make_arena();
    entity_registry entities{memory, 2};
    const entity e = entities.create();
    entities.destroy_later(e);
    EXPECT_FALSE(entities.is_marked(entity{}));
    EXPECT_FALSE(entities.is_marked(entity{2, e.generation()}));
    EXPECT_FALSE(entities.is_marked(entity{e.index(), e.generation() + 2}));
}

TEST(EntityRegistryTest, EntityAtFindsTheLiveOnes) {
    arena memory = make_arena();
    entity_registry entities{memory, 2};
    const entity e = entities.create();
    EXPECT_EQ(entities.entity_at(0), e);
    EXPECT_TRUE(entities.entity_at(1).is_null()); // libre
    EXPECT_TRUE(entities.entity_at(2).is_null()); // no existe
}

// Marcar a una de la segunda palabra del mapa de bits también se nota.
TEST(EntityRegistryTest, MarkedSaysIfThereIsAny) {
    arena memory = make_arena();
    entity_registry entities{memory, 70};
    entity last;
    for (int i = 0; i < 70; ++i) {
        last = entities.create();
    }
    EXPECT_FALSE(entities.marked().any());
    entities.destroy_later(last);
    EXPECT_TRUE(entities.marked().any());
}

TEST(EntityRegistryDeathTest, DestroyLaterOfAnEntityThatIsNotAliveAborts) {
    arena memory = make_arena();
    entity_registry entities{memory, 2};
    EXPECT_DEATH(entities.destroy_later(entity{}),
                 "tabla \"entidades\": destroy_later de una entidad que no está viva");
}

// Su capacidad es un contrato: quedarse corta es un error de dimensionamiento.
TEST(EntityRegistryDeathTest, CreateWhenFullAbortsWithTheName) {
    arena memory = make_arena();
    entity_registry entities{memory, 2};
    (void)entities.create();
    (void)entities.create();
    EXPECT_DEATH((void)entities.create(), "tabla \"entidades\" llena: capacidad 2");
}

} // namespace
