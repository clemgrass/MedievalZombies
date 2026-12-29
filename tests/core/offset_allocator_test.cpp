#include "mz/core/arena.h"
#include "mz/core/offset_allocator.h"
#include "mz/core/region.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mz::core::allocation;
using mz::core::arena;
using mz::core::offset_allocator;
using mz::core::offset_error;
using mz::core::region;

constexpr std::uint32_t kib = std::uint32_t{1} << 10U;
constexpr std::uint32_t mib = std::uint32_t{1} << 20U;

arena make_arena(std::size_t size = std::size_t{64} * kib) {
    auto created = region::create("bloques", size);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

// Pide en un allocator que el test sabe que tiene lugar.
allocation take(offset_allocator &offsets, std::uint32_t size, std::uint32_t alignment = 16) {
    auto taken = offsets.allocate(size, alignment);
    MZ_CHECK(taken.has_value(), "el test esperaba lugar en \"{}\"", offsets.name());
    return taken.value();
}

// Que todo el rango sea un solo bloque libre.
void expect_one_free_block(const offset_allocator &offsets) {
    EXPECT_EQ(offsets.used(), 0U);
    EXPECT_EQ(offsets.allocation_count(), 0U);
    const auto free = offsets.measure_free_space();
    EXPECT_EQ(free.m_block_count, 1U);
    EXPECT_EQ(free.m_bytes, offsets.capacity());
    EXPECT_EQ(free.m_largest, offsets.capacity());
}

TEST(OffsetAllocatorTest, StartsAsOneFreeBlock) {
    arena memory = make_arena();
    const offset_allocator offsets{memory, 64 * kib, 8, "pedazos"};
    EXPECT_EQ(offsets.capacity(), 64U * kib);
    EXPECT_EQ(offsets.name(), "pedazos");
    EXPECT_EQ(offsets.peak(), 0U);
    EXPECT_EQ(offsets.failures(), 0U);
    expect_one_free_block(offsets);
}

// --- Pedir ---

TEST(OffsetAllocatorTest, AllocationsFollowEachOther) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64 * kib, 8, "seguidos"};
    const allocation a = take(offsets, 256);
    const allocation b = take(offsets, 1024);
    EXPECT_EQ(a.m_offset, 0U);
    EXPECT_EQ(a.m_size, 256U);
    EXPECT_EQ(b.m_offset, 256U);
    EXPECT_EQ(b.m_size, 1024U);
    EXPECT_EQ(offsets.used(), 1280U);
    EXPECT_EQ(offsets.allocation_count(), 2U);
}

// El tamaño se redondea al múltiplo de 16, y m_size dice lo que quedó reservado.
TEST(OffsetAllocatorTest, SizesRoundUpToTheGranularity) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64 * kib, 8, "redondeo"};
    EXPECT_EQ(take(offsets, 1).m_size, 16U);
    EXPECT_EQ(take(offsets, 16).m_size, 16U);
    EXPECT_EQ(take(offsets, 17).m_size, 32U);
    EXPECT_EQ(offsets.used(), 64U);
}

TEST(OffsetAllocatorTest, TheWholeRangeFitsInOneAllocation) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64 * kib, 8, "entero"};
    const allocation all = take(offsets, 64 * kib);
    EXPECT_EQ(all.m_offset, 0U);
    EXPECT_EQ(offsets.measure_free_space().m_block_count, 0U);
    offsets.free(all);
    expect_one_free_block(offsets);
}

// --- Alineación ---

// El hueco que deja la alineación no se pierde: queda libre y se puede pedir.
TEST(OffsetAllocatorTest, TheGapBeforeAnAlignedBlockStaysFree) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64 * kib, 8, "alineado"};
    const allocation first = take(offsets, 16);
    const allocation aligned = take(offsets, 512, 4096);
    EXPECT_EQ(aligned.m_offset, 4096U);
    EXPECT_EQ(offsets.used(), 16U + 512U);
    EXPECT_EQ(offsets.measure_free_space().m_block_count, 2U);

    const allocation in_the_gap = take(offsets, 1024);
    EXPECT_EQ(in_the_gap.m_offset, 16U);

    offsets.free(first);
    offsets.free(aligned);
    offsets.free(in_the_gap);
    expect_one_free_block(offsets);
}

// Una alineación menor que la granularidad ya se cumple sola.
TEST(OffsetAllocatorTest, SmallAlignmentsAddNothing) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64, 4, "chica"};
    EXPECT_EQ(take(offsets, 16, 1).m_offset, 0U);
    EXPECT_EQ(take(offsets, 48, 4).m_offset, 16U);
}

// --- Devolver y unir ---

// Cuatro bloques seguidos que llenan el rango: lo libre es solo lo que se devuelve.
class OffsetAllocatorMergeTest : public testing::Test {
protected:
    arena m_memory = make_arena();
    offset_allocator m_offsets{m_memory, 4 * kib, 4, "vecinos"};
    allocation m_a = take(m_offsets, kib);
    allocation m_b = take(m_offsets, kib);
    allocation m_c = take(m_offsets, kib);
    allocation m_d = take(m_offsets, kib);
};

TEST_F(OffsetAllocatorMergeTest, WithoutFreeNeighborsTheBlockStaysAlone) {
    m_offsets.free(m_b);
    EXPECT_EQ(m_offsets.measure_free_space().m_block_count, 1U);
    EXPECT_EQ(m_offsets.measure_free_space().m_largest, kib);
    EXPECT_EQ(take(m_offsets, kib).m_offset, m_b.m_offset);
}

TEST_F(OffsetAllocatorMergeTest, MergesWithTheFreeBlockBefore) {
    m_offsets.free(m_b);
    m_offsets.free(m_c);
    EXPECT_EQ(m_offsets.measure_free_space().m_block_count, 1U);
    EXPECT_EQ(take(m_offsets, 2 * kib).m_offset, m_b.m_offset);
}

TEST_F(OffsetAllocatorMergeTest, MergesWithTheFreeBlockAfter) {
    m_offsets.free(m_c);
    m_offsets.free(m_b);
    EXPECT_EQ(m_offsets.measure_free_space().m_block_count, 1U);
    EXPECT_EQ(take(m_offsets, 2 * kib).m_offset, m_b.m_offset);
}

TEST_F(OffsetAllocatorMergeTest, MergesWithBothSides) {
    m_offsets.free(m_a);
    m_offsets.free(m_c);
    EXPECT_EQ(m_offsets.measure_free_space().m_block_count, 2U);
    m_offsets.free(m_b);
    EXPECT_EQ(m_offsets.measure_free_space().m_block_count, 1U);
    EXPECT_EQ(take(m_offsets, 3 * kib).m_offset, 0U);
}

// Tres bloques libres del mismo tamaño comparten lista: sacar el del medio (al unirlo con su
// vecino) deja a los otros dos en ella.
TEST(OffsetAllocatorTest, ABlockLeavesTheMiddleOfItsFreeList) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 6 * kib, 6, "lista"};
    std::vector<allocation> blocks;
    blocks.reserve(6);
    for (int i = 0; i < 6; ++i) {
        blocks.push_back(take(offsets, kib));
    }
    offsets.free(blocks[0]);
    offsets.free(blocks[2]);
    offsets.free(blocks[5]);
    offsets.free(blocks[3]); // se une con el 2, que está en el medio de la lista
    EXPECT_EQ(offsets.measure_free_space().m_block_count, 3U);
    EXPECT_EQ(take(offsets, 2 * kib).m_offset, 2U * kib);
    EXPECT_EQ(take(offsets, kib).m_offset, 5U * kib);
    EXPECT_EQ(take(offsets, kib).m_offset, 0U);
}

TEST(OffsetAllocatorTest, ThePeakDoesNotGoDown) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64 * kib, 8, "pico"};
    const allocation a = take(offsets, 4 * kib);
    const allocation b = take(offsets, 8 * kib);
    offsets.free(a);
    offsets.free(b);
    take(offsets, kib);
    EXPECT_EQ(offsets.used(), kib);
    EXPECT_EQ(offsets.peak(), 12U * kib);
}

// --- Mover ---

// Lo asignado sigue valiendo en el allocator nuevo. El origen queda sin capacidad: no tiene
// nada, y pedirle devuelve un error en vez de usar datos que ya no son suyos.
TEST(OffsetAllocatorTest, MovingKeepsTheAllocationsAndEmptiesTheSource) {
    arena memory = make_arena();
    offset_allocator source{memory, 4 * kib, 4, "mover"};
    const allocation a = take(source, kib);
    const allocation b = take(source, kib);
    source.free(a);
    ASSERT_FALSE(source.allocate(8 * kib, 16).has_value());

    offset_allocator target{std::move(source)};
    EXPECT_EQ(target.name(), "mover");
    EXPECT_EQ(target.capacity(), 4U * kib);
    EXPECT_EQ(target.used(), kib);
    EXPECT_EQ(target.peak(), 2U * kib);
    EXPECT_EQ(target.allocation_count(), 1U);
    EXPECT_EQ(target.failures(), 1U);
    EXPECT_EQ(take(target, kib).m_offset, a.m_offset);

    // NOLINTBEGIN(bugprone-use-after-move): el estado del origen movido es parte del contrato.
    EXPECT_EQ(source.capacity(), 0U);
    EXPECT_EQ(source.used(), 0U);
    EXPECT_EQ(source.allocation_count(), 0U);
    EXPECT_EQ(source.failures(), 0U);
    EXPECT_EQ(source.measure_free_space().m_block_count, 0U);
    EXPECT_FALSE(source.allocate(16, 16).has_value());
    // NOLINTEND(bugprone-use-after-move)

    target.free(b);
    EXPECT_EQ(target.used(), kib);
}

// --- Cuando no hay lugar ---

TEST(OffsetAllocatorTest, WithoutABlockThatFitsItReturnsAnError) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 8, "lleno"};
    take(offsets, 3 * kib);
    const auto refused = offsets.allocate(2 * kib, 16);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error(), offset_error::no_space);
    EXPECT_EQ(offsets.failures(), 1U);
    // El intento no cambió nada: lo que quedaba sigue libre.
    EXPECT_EQ(offsets.used(), 3U * kib);
    EXPECT_EQ(take(offsets, kib).m_offset, 3U * kib);
}

// Fragmentación: hay 2 KiB libres, pero ningún bloque de 2 KiB.
TEST(OffsetAllocatorTest, FreeBytesInSeparateBlocksDoNotAddUp) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 4, "fragmentado"};
    const allocation a = take(offsets, kib);
    take(offsets, kib);
    const allocation c = take(offsets, kib);
    take(offsets, kib);
    offsets.free(a);
    offsets.free(c);
    EXPECT_EQ(offsets.measure_free_space().m_bytes, 2U * kib);
    EXPECT_EQ(offsets.measure_free_space().m_largest, kib);
    const auto refused = offsets.allocate(2 * kib, 16);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error(), offset_error::no_space);
}

// Un tamaño cerca de 2^32 no da la vuelta al redondearlo ni al sumarle la alineación.
TEST(OffsetAllocatorTest, HugeSizesReturnAnError) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 8, "enorme"};
    for (const std::uint32_t size : {4U * kib + 1U, 0xFFFF'FFF0U, 0xFFFF'FFFFU}) {
        const auto refused = offsets.allocate(size, 4096);
        ASSERT_FALSE(refused.has_value()) << size;
        EXPECT_EQ(refused.error(), offset_error::no_space);
    }
    expect_one_free_block(offsets);
}

// Los datos de los bloques tienen un tope fijo, el que se dio al crear el allocator.
TEST(OffsetAllocatorTest, PastItsAllocationLimitItReturnsAnError) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 64 * kib, 2, "tope"};
    const allocation a = take(offsets, 16);
    take(offsets, 16);
    const auto refused = offsets.allocate(16, 16);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error(), offset_error::too_many_allocations);
    EXPECT_EQ(offsets.failures(), 1U);
    offsets.free(a);
    EXPECT_TRUE(offsets.allocate(16, 16).has_value());
}

// El peor caso de los datos: con N asignaciones, un hueco libre antes de cada una y otro al
// final. Son 2N + 1 bloques, y entran todos.
TEST(OffsetAllocatorTest, AGapAroundEveryAllocationFits) {
    arena memory = make_arena();
    constexpr std::uint32_t count = 4;
    offset_allocator offsets{memory, 64 * kib, count, "huecos"};
    // Ocupa el comienzo, para que el primer bloque alineado también deje un hueco.
    const allocation start = take(offsets, 16);
    std::vector<allocation> aligned;
    aligned.reserve(count);
    for (std::uint32_t i = 0; i + 1 < count; ++i) {
        aligned.push_back(take(offsets, 16, 4096));
    }
    offsets.free(start);
    // Lo libre más grande es lo del final, así que este también sale de ahí.
    aligned.push_back(take(offsets, 32 * kib, 4096));
    EXPECT_EQ(offsets.allocation_count(), count);
    EXPECT_EQ(offsets.measure_free_space().m_block_count, count + 1U);
    for (const allocation &a : aligned) {
        offsets.free(a);
    }
    expect_one_free_block(offsets);
}

// --- La memoria administrada ---

// El allocator recibe un tamaño, no un puntero, y aquí administra casi 4 GiB que no existen:
// solo hay detrás una arena de 64 KiB para sus datos. Si leyera o escribiera lo que
// administra, no tendría dónde. De paso, los offsets llegan al final de los 32 bits.
TEST(OffsetAllocatorTest, ManagesARangeWithoutMemoryBehindIt) {
    arena memory = make_arena();
    constexpr std::uint32_t capacity = 0xFFFF'FFF0U;
    offset_allocator offsets{memory, capacity, 8, "sin memoria"};
    const allocation low = take(offsets, 2048 * mib);
    const allocation high = take(offsets, 1024 * mib, 64 * kib);
    EXPECT_EQ(high.m_offset, 2048U * mib);
    const allocation last = take(offsets, 960 * mib, 64 * kib);
    EXPECT_EQ(last.m_offset, 3072U * mib);
    offsets.free(high);
    offsets.free(low);
    offsets.free(last);
    expect_one_free_block(offsets);
}

// --- Errores del programador ---

TEST(OffsetAllocatorDeathTest, FreeingTwiceAborts) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 4, "doble"};
    const allocation a = take(offsets, kib);
    offsets.free(a);
    EXPECT_DEATH(offsets.free(a), "\"doble\": free de algo que no está asignado");
}

// Lo mismo aunque el lugar ya sea de otro: la generación los distingue.
TEST(OffsetAllocatorDeathTest, FreeingAReusedBlockAborts) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 4, "reusado"};
    const allocation old = take(offsets, kib);
    offsets.free(old);
    const allocation current = take(offsets, kib);
    ASSERT_EQ(current.m_offset, old.m_offset);
    EXPECT_DEATH(offsets.free(old), "\"reusado\": free de algo que no está asignado");
}

TEST(OffsetAllocatorDeathTest, FreeingNothingAborts) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 4, "nada"};
    EXPECT_DEATH(offsets.free(allocation{}), "\"nada\": free de algo que no está asignado");
}

// El primer bloque de un allocator nuevo tiene los mismos números que la primera asignación
// de otro, pero está libre.
TEST(OffsetAllocatorDeathTest, FreeingAFreeBlockOfAnotherAllocatorAborts) {
    arena memory = make_arena();
    offset_allocator owner{memory, 4 * kib, 4, "dueño"};
    offset_allocator other{memory, 4 * kib, 4, "otro"};
    const allocation a = take(owner, kib);
    EXPECT_DEATH(other.free(a), "\"otro\": free de algo que no está asignado");
}

TEST(OffsetAllocatorDeathTest, AllocatingZeroBytesAborts) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 4, "cero"};
    EXPECT_DEATH((void)offsets.allocate(0, 16), "\"cero\": pedido de 0 bytes");
}

TEST(OffsetAllocatorDeathTest, AnAlignmentThatIsNotAPowerOfTwoAborts) {
    arena memory = make_arena();
    offset_allocator offsets{memory, 4 * kib, 4, "alineación"};
    EXPECT_DEATH((void)offsets.allocate(16, 48), "alineación 48");
    EXPECT_DEATH((void)offsets.allocate(16, 0), "alineación 0");
}

TEST(OffsetAllocatorDeathTest, AnInvalidCapacityAborts) {
    arena memory = make_arena();
    EXPECT_DEATH((offset_allocator{memory, 0, 4, "vacío"}), "\"vacío\": capacidad 0");
    EXPECT_DEATH((offset_allocator{memory, 100, 4, "suelto"}), "\"suelto\": capacidad 100");
}

TEST(OffsetAllocatorDeathTest, AnInvalidAllocationLimitAborts) {
    arena memory = make_arena();
    EXPECT_DEATH((offset_allocator{memory, kib, 0, "sin tope"}), "tope de 0 asignaciones");
    EXPECT_DEATH((offset_allocator{memory, kib, 0x8000'0000U, "pasado"}),
                 "tope de 2147483648 asignaciones");
}

// --- Propiedades ---

// Los huecos entre lo vivo, calculados sin el allocator: ordena por offset y mira qué queda
// en el medio. También comprueba que dos bloques no se pisen y que ninguno se salga.
struct gaps {
    std::uint32_t m_bytes = 0;
    std::uint32_t m_count = 0;
    std::uint32_t m_largest = 0;
};

gaps find_gaps(std::vector<allocation> live, std::uint32_t capacity) {
    std::ranges::sort(live, {}, &allocation::m_offset);
    gaps found;
    std::uint32_t end = 0;
    const auto add_gap = [&](std::uint32_t begin) {
        if (begin > end) {
            const std::uint32_t size = begin - end;
            found.m_bytes += size;
            ++found.m_count;
            found.m_largest = std::max(found.m_largest, size);
        }
    };
    for (const allocation &a : live) {
        EXPECT_GE(a.m_offset, end) << "dos bloques se pisan";
        add_gap(a.m_offset);
        end = a.m_offset + a.m_size;
    }
    EXPECT_LE(end, capacity) << "un bloque se sale del rango";
    add_gap(capacity);
    return found;
}

// Secuencias al azar de pedir y devolver. El modelo es la lista de lo vivo: lo libre es lo
// que queda entre medio, y tiene que ser justo lo que dice el allocator (los mismos bytes en
// la misma cantidad de bloques, así que ningún par de vecinos quedó sin unir).
TEST(OffsetAllocatorProperty, BehavesLikeAListOfLiveBlocks) {
    mz::test::property_rng rng;
    constexpr std::uint32_t capacity = 64 * kib;
    constexpr std::uint32_t max_allocations = 16;
    std::uint32_t no_space = 0;
    std::uint32_t too_many = 0;
    arena memory = make_arena();

    for (int sequence = 0; sequence < 2000; ++sequence) {
        memory.reset();
        offset_allocator offsets{memory, capacity, max_allocations, "modelo"};
        std::vector<allocation> live;
        gaps expected = find_gaps(live, capacity);
        // Unas secuencias piden bloques chicos (se acaban las asignaciones) y otras, grandes
        // (se acaba el lugar).
        const std::uint32_t biggest = std::uint32_t{64} << (rng.next_u32() % 9U);

        for (int step = 0; step < 60; ++step) {
            if (rng.next_u32() % 3U < 2U) {
                const std::uint32_t size = 1U + (rng.next_u32() % biggest);
                const std::uint32_t alignment = std::uint32_t{1} << (rng.next_u32() % 11U);
                const std::uint32_t largest = expected.m_largest;
                const auto taken = offsets.allocate(size, alignment);
                if (taken.has_value()) {
                    ASSERT_EQ(taken.value().m_offset % alignment, 0U);
                    ASSERT_GE(taken.value().m_size, size);
                    ASSERT_LT(taken.value().m_size, size + 16U);
                    live.push_back(taken.value());
                } else if (taken.error() == offset_error::too_many_allocations) {
                    ASSERT_EQ(live.size(), max_allocations);
                    ++too_many;
                } else {
                    // Solo falla si ningún hueco llega al pedido más su alineación, con el
                    // 1/32 que se puede perder por buscar por clases.
                    const std::uint32_t needed = size + 15U + alignment;
                    ASSERT_LT(largest, needed + (needed / 32U) + 1U);
                    ++no_space;
                }
            } else if (!live.empty()) {
                const std::size_t victim = rng.next_u32() % live.size();
                offsets.free(live[victim]);
                live.erase(live.begin() + static_cast<std::ptrdiff_t>(victim));
            }

            expected = find_gaps(live, capacity);
            const auto free = offsets.measure_free_space();
            ASSERT_EQ(free.m_bytes, expected.m_bytes);
            ASSERT_EQ(free.m_block_count, expected.m_count);
            ASSERT_EQ(free.m_largest, expected.m_largest);
            ASSERT_EQ(offsets.used() + free.m_bytes, capacity);
            ASSERT_EQ(offsets.allocation_count(), live.size());
            if (HasFailure()) {
                return;
            }
        }

        while (!live.empty()) {
            const std::size_t victim = rng.next_u32() % live.size();
            offsets.free(live[victim]);
            live.erase(live.begin() + static_cast<std::ptrdiff_t>(victim));
        }
        expect_one_free_block(offsets);
    }
    // El test pasó por los dos errores, no solo por el camino feliz.
    EXPECT_GT(no_space, 0U);
    EXPECT_GT(too_many, 0U);
}

} // namespace
