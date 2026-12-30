#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/quat.h"
#include "mz/core/region.h"
#include "mz/core/state_hash.h"
#include "mz/core/state_hasher.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/core/world.h"
#include "mz/core/zone.h"
#include "mz/test/diagram_example.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::previous_transform;
using mz::core::quat;
using mz::core::region;
using mz::core::state_hash;
using mz::core::state_hasher;
using mz::core::transform;
using mz::core::vec3;
using mz::core::world;

constexpr std::size_t kib = std::size_t{1} << 10U;

arena make_arena(std::size_t size) {
    auto created = region::create("hash", size);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

// --- El mezclador ---

std::uint64_t hash_of_text(std::string_view text) {
    state_hasher h;
    for (const char c : text) {
        h.mix(c);
    }
    return h.value();
}

template <typename... Values> std::uint64_t hash_of(Values... values) {
    state_hasher h;
    (h.mix(values), ...);
    return h.value();
}

template <typename T>
concept mixable = requires(state_hasher &h, T value) { h.mix(value); };

// Un struct entero no se mezcla: entrarían los bytes de relleno. Un puntero tampoco: la
// dirección cambia en cada ejecución.
static_assert(mixable<std::uint32_t> && mixable<bool> && mixable<float> && mixable<entity>);
static_assert(!mixable<const int *> && !mixable<transform>);

// Los valores de referencia de FNV-1a de 64 bits (RFC 9923).
TEST(StateHasherTest, IsFnv1a) {
    EXPECT_EQ(hash_of_text(""), 0xcbf29ce484222325U);
    EXPECT_EQ(hash_of_text("a"), 0xaf63dc4c8601ec8cU);
    EXPECT_EQ(hash_of_text("foobar"), 0x85944171f73967e8U);
}

// Del byte menos significativo al más significativo, sin mirar cómo los guarda la máquina.
TEST(StateHasherTest, IntegersGoLowByteFirst) {
    EXPECT_EQ(hash_of(std::uint32_t{0x64636261U}), hash_of_text("abcd"));
    EXPECT_EQ(hash_of(std::uint64_t{0x6867666564636261U}), hash_of_text("abcdefgh"));
    EXPECT_EQ(hash_of(std::int16_t{-1}), hash_of_text("\xff\xff"));
    EXPECT_EQ(hash_of(true), hash_of_text("\x01"));
}

TEST(StateHasherTest, FloatsGoByTheirBits) {
    EXPECT_EQ(hash_of(1.0F), hash_of(std::uint32_t{0x3f800000U}));
    // Son iguales con ==, pero no son el mismo estado: 1/x da infinitos opuestos.
    EXPECT_NE(hash_of(0.0F), hash_of(-0.0F));
    EXPECT_EQ(hash_of(std::numeric_limits<float>::infinity()), hash_of(std::uint32_t{0x7f800000U}));
}

TEST(StateHasherTest, MathTypesAndHandlesGoFieldByField) {
    EXPECT_EQ(hash_of(vec3{1.0F, 2.0F, 3.0F}), hash_of(1.0F, 2.0F, 3.0F));
    EXPECT_EQ(hash_of(quat{1.0F, 2.0F, 3.0F, 4.0F}), hash_of(1.0F, 2.0F, 3.0F, 4.0F));
    EXPECT_EQ(hash_of(entity{7, 3}), hash_of(std::uint32_t{7}, std::uint32_t{3}));
}

// El criterio del ticket. No es solo probable: cada mezcla se puede deshacer (un xor y una
// multiplicación por un impar), así que dos estados que difieren en un byte nunca se juntan.
TEST(StateHasherProperty, FlippingAnyBitOfAFloatChangesTheHash) {
    mz::test::property_rng rng;
    for (int round = 0; round < 500; ++round) {
        const float before = rng.next_float(-100.0F, 100.0F);
        const float after = rng.next_float(-100.0F, 100.0F);
        const float x = rng.next_float(-100.0F, 100.0F);
        for (std::uint32_t bit = 0; bit < 32; ++bit) {
            const auto flipped =
                std::bit_cast<float>(std::bit_cast<std::uint32_t>(x) ^ (std::uint32_t{1} << bit));
            if (std::isnan(flipped)) {
                continue;
            }
            ASSERT_NE(hash_of(before, x, after), hash_of(before, flipped, after))
                << "bit " << bit << " de " << x;
        }
    }
}

// Solo Debug lo revisa. Con el signo y sin él: el bit de signo no hace a un número menos NaN.
#ifndef NDEBUG
TEST(StateHasherDeathTest, ANanAborts) {
    state_hasher h;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_DEATH(h.mix(nan), "NaN");
    EXPECT_DEATH(h.mix(-nan), "NaN");
}
#endif

// --- El mundo ---

struct place {
    static constexpr std::string_view name = "lugar";
    float m_x = 0.0F;
};
void hash_fields(state_hasher &h, const place &p) {
    MZ_TRACE_ONLY();
    const auto &[x] = p;
    h.mix(x);
}

// Los mismos datos que place, en otra tabla.
struct speed {
    static constexpr std::string_view name = "velocidad";
    float m_x = 0.0F;
};
void hash_fields(state_hasher &h, const speed &s) {
    MZ_TRACE_ONLY();
    const auto &[x] = s;
    h.mix(x);
}

struct sparkle {
    static constexpr std::string_view name = "brillo";
    static constexpr bool is_presentation = true;
    float m_glow = 0.0F;
};

// Un byte y un float: entre los dos quedan 3 bytes de relleno.
struct with_gap {
    static constexpr std::string_view name = "con huecos";
    std::uint8_t m_kind = 0;
    float m_amount = 0.0F;
};
static_assert(sizeof(with_gap) == 8);
void hash_fields(state_hasher &h, const with_gap &g) {
    MZ_TRACE_ONLY();
    const auto &[kind, amount] = g;
    h.mix(kind);
    h.mix(amount);
}

struct undeclared {
    static constexpr std::string_view name = "sin declarar";
    float m_x = 0.0F;
};

struct contradictory {
    static constexpr std::string_view name = "contradictorio";
    static constexpr bool is_presentation = true;
};
[[maybe_unused]] void hash_fields(state_hasher & /*h*/, const contradictory & /*c*/) {}

// Cada componente dice si es estado o presentación. Olvidarlo, o decir las dos cosas, no compila.
static_assert(mz::core::hashable_world<world<place, sparkle>>);
static_assert(mz::core::hashable_world<world<transform, previous_transform>>);
static_assert(!mz::core::hashable_world<world<place, undeclared>>);
static_assert(!mz::core::hashable_world<world<place, contradictory>>);

using test_world = world<place, speed, sparkle>;

// Un mundo con su propia memoria, para comparar dos.
struct isolated_world {
    arena m_memory = make_arena(16 * kib);
    test_world m_world{m_memory, 70};
};

entity create_at(test_world &w, float x) {
    const entity e = w.entities().create();
    w.table<place>().add(e, {.m_x = x});
    return e;
}

void destroy_now(test_world &w, entity e) {
    w.entities().destroy_later(e);
    w.destroy_marked();
}

// Qué entra y en qué orden: este es el formato. Si cambia, los hashes guardados dejan de servir.
TEST(StateHashTest, MixesTheRegistryAndThenEachTable) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 4};
    const entity a = create_at(w, 1.0F);
    const entity gone = w.entities().create();
    const entity b = create_at(w, 2.0F);
    w.table<speed>().add(b, {.m_x = 3.0F});
    w.table<sparkle>().add(b, {.m_glow = 4.0F});
    destroy_now(w, gone);

    state_hasher expected;
    // Las entidades vivas.
    expected.mix(std::uint32_t{2});
    expected.mix(a);
    expected.mix(b);
    // Los índices libres, en el orden en que se van a entregar: el recién liberado, con su
    // generación, y el que nunca se usó.
    expected.mix(gone.index());
    expected.mix(gone.generation() + 1);
    expected.mix(std::uint32_t{3});
    expected.mix(std::uint32_t{0});
    // Los lugares, las velocidades, y nada de los brillos.
    expected.mix(std::uint32_t{2});
    expected.mix(a);
    expected.mix(1.0F);
    expected.mix(b);
    expected.mix(2.0F);
    expected.mix(std::uint32_t{1});
    expected.mix(b);
    expected.mix(3.0F);
    EXPECT_EQ(state_hash(w), expected.value());
}

TEST(StateHashTest, TheSameHistoryGivesTheSameHash) {
    isolated_world a;
    isolated_world b;
    EXPECT_EQ(state_hash(a.m_world), state_hash(b.m_world));
    for (test_world *w : {&a.m_world, &b.m_world}) {
        const entity first = create_at(*w, 1.0F);
        create_at(*w, 2.0F);
        destroy_now(*w, first);
        create_at(*w, 3.0F);
    }
    EXPECT_EQ(state_hash(a.m_world), state_hash(b.m_world));
}

// El orden del denso depende de la historia, pero no decide nada de la simulación: todo se
// recorre en orden de id.
TEST(StateHashTest, TheDenseOrderDoesNotCount) {
    isolated_world a;
    isolated_world b;
    std::vector<entity> e;
    for (int i = 0; i < 3; ++i) {
        e.push_back(a.m_world.entities().create());
        ASSERT_EQ(b.m_world.entities().create(), e.back());
    }
    for (const std::size_t i : {0U, 1U, 2U}) {
        a.m_world.table<place>().add(e[i], {.m_x = static_cast<float>(i)});
    }
    for (const std::size_t i : {2U, 0U, 1U}) {
        b.m_world.table<place>().add(e[i], {.m_x = static_cast<float>(i)});
    }
    ASSERT_NE(a.m_world.table<place>().owners()[0], b.m_world.table<place>().owners()[0]);
    EXPECT_EQ(state_hash(a.m_world), state_hash(b.m_world));
}

// Cambia de dueña, cambia de tabla, o una entidad sin componentes: todo es estado.
TEST(StateHashTest, WhoHasEachComponentCounts) {
    std::vector<std::uint64_t> hashes;
    for (int variant = 0; variant < 4; ++variant) {
        isolated_world i;
        test_world &w = i.m_world;
        const entity first = w.entities().create();
        const entity second = w.entities().create();
        if (variant == 0) {
            w.table<place>().add(first, {.m_x = 1.0F});
        } else if (variant == 1) {
            w.table<place>().add(second, {.m_x = 1.0F});
        } else if (variant == 2) {
            w.table<speed>().add(first, {.m_x = 1.0F});
        }
        hashes.push_back(state_hash(w));
    }
    for (std::size_t i = 0; i < hashes.size(); ++i) {
        for (std::size_t j = i + 1; j < hashes.size(); ++j) {
            EXPECT_NE(hashes[i], hashes[j]) << i << " y " << j;
        }
    }
}

// Las mismas entidades vivas, con los índices libres en otro orden: hoy son iguales, y la próxima
// entidad ya no.
TEST(StateHashTest, TheOrderOfTheFreeIndicesCounts) {
    isolated_world a;
    isolated_world b;
    for (test_world *w : {&a.m_world, &b.m_world}) {
        const entity first = w->entities().create();
        const entity second = w->entities().create();
        create_at(*w, 1.0F);
        const bool ascending = w == &a.m_world;
        destroy_now(*w, ascending ? first : second);
        destroy_now(*w, ascending ? second : first);
    }
    EXPECT_NE(state_hash(a.m_world), state_hash(b.m_world));
    EXPECT_NE(a.m_world.entities().create(), b.m_world.entities().create());
}

TEST(StateHashTest, PresentationDoesNotCount) {
    isolated_world i;
    const entity e = create_at(i.m_world, 1.0F);
    const std::uint64_t before = state_hash(i.m_world);
    i.m_world.table<sparkle>().add(e, {.m_glow = 1.0F});
    EXPECT_EQ(state_hash(i.m_world), before);
}

// El criterio del ticket: dos componentes con los mismos campos y distinto relleno.
TEST(StateHashTest, PaddingDoesNotCount) {
    arena memory = make_arena(4 * kib);
    world<with_gap> w{memory, 4};
    const entity e = w.entities().create();
    with_gap &g = w.table<with_gap>().add(e, {.m_kind = 5, .m_amount = 2.5F});
    constexpr std::size_t gap_start = sizeof(g.m_kind);
    constexpr std::size_t gap_size = offsetof(with_gap, m_amount) - gap_start;
    static_assert(gap_size == 3);
    auto *bytes = reinterpret_cast<std::byte *>(&g);

    std::memset(bytes + gap_start, 0x00, gap_size);
    const std::uint64_t with_zeros = state_hash(w);
    std::memset(bytes + gap_start, 0xff, gap_size);
    // El relleno cambió de verdad: si no, el test no probaría nada.
    ASSERT_EQ(bytes[gap_start], std::byte{0xff});
    EXPECT_EQ(state_hash(w), with_zeros);
}

// Todos los campos de transform cuentan, y previous_transform no: solo lo lee el render.
TEST(StateHashTest, TransformCountsAndPreviousTransformDoesNot) {
    arena memory = make_arena(4 * kib);
    world<transform, previous_transform> w{memory, 4};
    const entity e = w.entities().create();
    transform &t = w.table<transform>().add(e, {});
    previous_transform &p = w.table<previous_transform>().add(e, {});
    const std::uint64_t start = state_hash(w);

    p.m_value.m_position.m_x = 1.0F;
    EXPECT_EQ(state_hash(w), start);
    for (float *field : {&t.m_position.m_x, &t.m_position.m_y, &t.m_position.m_z, &t.m_rotation.m_x,
                         &t.m_rotation.m_y, &t.m_rotation.m_z, &t.m_rotation.m_w}) {
        const float saved = std::exchange(*field, 0.5F);
        EXPECT_NE(state_hash(w), start);
        *field = saved;
    }
    EXPECT_EQ(state_hash(w), start);
}

// Con entidades marcadas, el paso no terminó: los recorridos ya las saltan y el registro todavía
// las cuenta. Solo Debug lo revisa.
#ifndef NDEBUG
TEST(StateHashDeathTest, HashingInTheMiddleOfAStepAborts) {
    isolated_world i;
    const entity e = create_at(i.m_world, 1.0F);
    i.m_world.entities().destroy_later(e);
    EXPECT_DEATH((void)state_hash(i.m_world), "marcadas");
}
#endif

// La misma historia al azar en dos mundos: el mismo hash en cada paso. Después, un solo bit de un
// float en uno de los dos.
TEST(StateHashProperty, FollowsTheHistoryUntilOneBitChanges) {
    mz::test::property_rng rng;
    isolated_world a;
    isolated_world b;
    std::vector<entity> live;
    for (int step = 0; step < 1000; ++step) {
        const std::uint32_t action = rng.next_u32() % 3U;
        if (live.empty() || (action == 0U && live.size() < a.m_world.entities().capacity())) {
            const float x = rng.next_float(-10.0F, 10.0F);
            live.push_back(create_at(a.m_world, x));
            ASSERT_EQ(create_at(b.m_world, x), live.back());
        } else if (action == 1U) {
            const std::size_t victim = rng.next_u32() % live.size();
            destroy_now(a.m_world, live[victim]);
            destroy_now(b.m_world, live[victim]);
            live.erase(live.begin() + static_cast<std::ptrdiff_t>(victim));
        } else {
            const entity e = live[rng.next_u32() % live.size()];
            const float x = rng.next_float(-10.0F, 10.0F);
            a.m_world.table<place>().get(e)->m_x = x;
            b.m_world.table<place>().get(e)->m_x = x;
        }
        ASSERT_EQ(state_hash(a.m_world), state_hash(b.m_world)) << "paso " << step;

        if (!live.empty()) {
            float &x = a.m_world.table<place>().get(live[rng.next_u32() % live.size()])->m_x;
            const float saved = x;
            // El bit más bajo de la mantisa: el cambio más chico que existe.
            x = std::bit_cast<float>(std::bit_cast<std::uint32_t>(x) ^ 1U);
            ASSERT_NE(state_hash(a.m_world), state_hash(b.m_world)) << "paso " << step;
            x = saved;
        }
    }
}

// --- El ejemplo del diagrama (docs/core/diagramas/hash-del-estado.d2) ---

// Tres entidades, se destruye la del medio, y las otras dos tienen un lugar.
TEST(StateHashDiagramTest, WritesTheDiagramExample) {
    arena memory = make_arena(4 * kib);
    test_world w{memory, 4};
    create_at(w, 1.0F);
    const entity gone = w.entities().create();
    const entity last = create_at(w, 2.0F);
    w.table<sparkle>().add(last, {.m_glow = 5.0F});
    destroy_now(w, gone);

    std::string live;
    for (std::uint32_t i = 0; i < w.entities().capacity(); ++i) {
        if (const entity e = w.entities().entity_at(i); !e.is_null()) {
            live += std::format("\\n{} (generación {})", e.index(), e.generation());
        }
    }
    std::string free;
    w.entities().for_each_free([&](std::uint32_t index, std::uint32_t generation) {
        free += std::format("\\n{} (generación {})", index, generation);
    });
    std::string places;
    w.table<place>().for_each([&](entity e, const place &p) {
        places += std::format("\\nla {}: {} = 0x{:08x}", e.index(), p.m_x,
                              std::bit_cast<std::uint32_t>(p.m_x));
    });
    const std::uint64_t hash = state_hash(w);
    float &x = w.table<place>().get(last)->m_x;
    x = std::bit_cast<float>(std::bit_cast<std::uint32_t>(x) ^ 1U);

    const std::string example = std::format(
        "# Generado por StateHashDiagramTest.WritesTheDiagramExample\n"
        "# (tests/core/state_hash_test.cpp). No se edita a mano.\n"
        "example_registry: \"viven {}:{}\\nlibres, en orden de entrega:{}\" {{class: example}}\n"
        "example_table: \"lugar, {} componentes:{}\\nbrillo: es presentación, no entra\" "
        "{{class: example}}\n"
        "example_hash: \"0x{:016x}\\ny con un solo bit distinto en un float:\\n0x{:016x}\" "
        "{{class: example}}\n",
        w.entities().size(), live, free, w.table<place>().size(), places, hash, state_hash(w));
    mz::test::expect_diagram_example("hash-del-estado.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
