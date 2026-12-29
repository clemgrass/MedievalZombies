#include "mz/core/tlsf_index.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>

namespace {

using mz::core::tlsf_index;

constexpr std::uint32_t max_size = std::numeric_limits<std::uint32_t>::max();

// El tamaño donde empieza una clase, calculado aparte: la clase s del nivel 0 mide s, y la
// del nivel f > 0 empieza en (32 + s) × 2^(f - 1). En 64 bits, porque el comienzo de la que
// seguiría a la última es 2^32.
std::uint64_t class_start(std::uint32_t size_class) {
    const std::uint32_t first = size_class / 32U;
    const std::uint64_t second = size_class % 32U;
    return first == 0 ? second : (32U + second) << (first - 1U);
}

// --- De un tamaño a su clase ---

// Hasta 32, cada tamaño tiene su propia clase.
TEST(TlsfIndexTest, SmallSizesHaveTheirOwnClass) {
    EXPECT_EQ(tlsf_index::class_of_block(0), 0U);
    EXPECT_EQ(tlsf_index::class_of_block(1), 1U);
    EXPECT_EQ(tlsf_index::class_of_block(31), 31U);
    EXPECT_EQ(tlsf_index::class_of_block(32), 32U);
    EXPECT_EQ(tlsf_index::class_of_request(1), 1U);
    EXPECT_EQ(tlsf_index::class_of_request(31), 31U);
    EXPECT_EQ(tlsf_index::class_of_request(32), 32U);
}

// 70 000 está entre 2^16 y 2^17, partido en 32 tramos de 2048: cae en el tramo 2, que va de
// 69 632 a 71 680. Es el nivel 12 (el 1 empieza en 32 = 2^5).
TEST(TlsfIndexTest, ABlockGoesToTheClassThatContainsItsSize) {
    constexpr std::uint32_t expected = (12U * 32U) + 2U;
    EXPECT_EQ(tlsf_index::class_of_block(70'000), expected);
    EXPECT_EQ(tlsf_index::class_of_block(69'632), expected);
    EXPECT_EQ(tlsf_index::class_of_block(71'679), expected);
    EXPECT_EQ(tlsf_index::class_of_block(71'680), expected + 1U);
}

// Un pedido busca desde la primera clase donde cualquier bloque alcanza: si no cae justo en
// el comienzo de un tramo, el siguiente.
TEST(TlsfIndexTest, ARequestStartsAtTheFirstClassWhereEveryBlockFits) {
    constexpr std::uint32_t containing = (12U * 32U) + 2U;
    EXPECT_EQ(tlsf_index::class_of_request(69'632), containing);
    EXPECT_EQ(tlsf_index::class_of_request(69'633), containing + 1U);
    EXPECT_EQ(tlsf_index::class_of_request(70'000), containing + 1U);
}

// El último tramo de una potencia de 2 sigue en el primero de la siguiente.
TEST(TlsfIndexTest, RoundingUpCrossesToTheNextPowerOfTwo) {
    EXPECT_EQ(tlsf_index::class_of_request(131'071), 13U * 32U);
    EXPECT_EQ(tlsf_index::class_of_block(131'072), 13U * 32U);
}

// El tamaño más grande entra en la última clase. Para pedirlo no hay clase que alcance.
TEST(TlsfIndexTest, TheBiggestSizeIsInTheLastClass) {
    EXPECT_EQ(tlsf_index::class_of_block(max_size), tlsf_index::class_count - 1U);
    EXPECT_EQ(tlsf_index::class_of_request(max_size), tlsf_index::class_count);
}

// --- Los mapas de bits ---

TEST(TlsfIndexTest, StartsWithoutClasses) {
    const tlsf_index index;
    EXPECT_EQ(index.find_at_least(0), std::nullopt);
}

TEST(TlsfIndexTest, FindsTheSameClass) {
    tlsf_index index;
    index.mark(100);
    EXPECT_EQ(index.find_at_least(100), 100U);
}

TEST(TlsfIndexTest, FindsABiggerClassInTheSameLevel) {
    tlsf_index index;
    index.mark(96 + 31);
    index.mark(96 + 7);
    EXPECT_EQ(index.find_at_least(96 + 3), 96U + 7U);
    EXPECT_EQ(index.find_at_least(96 + 8), 96U + 31U);
}

// Si en el nivel del pedido no queda nada, el primer mapa dice qué nivel mirar.
TEST(TlsfIndexTest, FindsTheSmallestClassOfAHigherLevel) {
    tlsf_index index;
    index.mark((3U * 32U) + 1U);  // el mismo nivel, pero más chica
    index.mark((9U * 32U) + 20U); // más arriba
    index.mark((9U * 32U) + 4U);
    index.mark(20U * 32U);
    EXPECT_EQ(index.find_at_least((3U * 32U) + 2U), (9U * 32U) + 4U);
}

TEST(TlsfIndexTest, DoesNotReturnASmallerClass) {
    tlsf_index index;
    index.mark(40);
    EXPECT_EQ(index.find_at_least(41), std::nullopt);
    EXPECT_EQ(index.find_at_least(64), std::nullopt);
}

TEST(TlsfIndexTest, TheLastClassCanBeFound) {
    tlsf_index index;
    constexpr std::uint32_t last = tlsf_index::class_count - 1U;
    index.mark(last);
    EXPECT_EQ(index.find_at_least(0), last);
    EXPECT_EQ(index.find_at_least(last), last);
}

// class_of_request puede devolver class_count: ninguna clase alcanza.
TEST(TlsfIndexTest, PastTheLastClassThereIsNothing) {
    tlsf_index index;
    index.mark(tlsf_index::class_count - 1U);
    EXPECT_EQ(index.find_at_least(tlsf_index::class_count), std::nullopt);
}

TEST(TlsfIndexTest, AClearedClassIsNoLongerFound) {
    tlsf_index index;
    index.mark(70);
    index.mark(75);
    index.mark(200);
    index.clear(70);
    EXPECT_EQ(index.find_at_least(65), 75U); // el nivel sigue teniendo otra clase
    index.clear(75);
    EXPECT_EQ(index.find_at_least(65), 200U); // el nivel quedó vacío
    index.clear(200);
    EXPECT_EQ(index.find_at_least(0), std::nullopt);
}

// --- Propiedades ---

// Un tamaño al azar, parejo entre potencias de 2 (y no casi siempre enorme).
std::uint32_t random_size(mz::test::property_rng &rng) {
    const std::uint32_t shift = rng.next_u32() % 32U;
    return std::max(rng.next_u32() >> shift, 1U);
}

TEST(TlsfIndexProperty, AClassContainsItsSizesAndARequestLosesAtMostOnePart) {
    mz::test::property_rng rng;
    for (int i = 0; i < 10'000; ++i) {
        const std::uint32_t size = random_size(rng);
        const std::uint32_t block = tlsf_index::class_of_block(size);
        ASSERT_LE(class_start(block), size);
        ASSERT_LT(size, class_start(block + 1U)) << "tamaño " << size;

        const std::uint32_t request = tlsf_index::class_of_request(size);
        ASSERT_GE(class_start(request), size);
        // Lo que se ignora es menos de 1/32 del pedido.
        ASSERT_LE(class_start(request) - size, size / 32U) << "tamaño " << size;
    }
}

TEST(TlsfIndexProperty, FindsTheSameClassAsASortedSet) {
    mz::test::property_rng rng;
    tlsf_index index;
    std::set<std::uint32_t> model;
    for (int i = 0; i < 10'000; ++i) {
        // Pocas marcadas a la vez, para que muchos niveles queden vacíos.
        if (model.size() < 12U && rng.next_u32() % 2U == 0U) {
            const std::uint32_t size_class = rng.next_u32() % tlsf_index::class_count;
            index.mark(size_class);
            model.insert(size_class);
        } else if (!model.empty()) {
            const auto victim = model.lower_bound(rng.next_u32() % (*model.rbegin() + 1U));
            index.clear(*victim);
            model.erase(victim);
        }
        const std::uint32_t wanted = rng.next_u32() % (tlsf_index::class_count + 1U);
        const auto found = model.lower_bound(wanted);
        const std::optional<std::uint32_t> expected =
            found == model.end() ? std::nullopt : std::optional{*found};
        ASSERT_EQ(index.find_at_least(wanted), expected) << "paso " << i;
    }
}

} // namespace
