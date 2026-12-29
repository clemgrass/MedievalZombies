// El reparto de un bloque de la GPU, sin Vulkan: la alineación de cada recurso, y la
// bufferImageGranularity entre buffers e imágenes vecinos. La UHD 620 reporta 1, así que en la
// máquina de desarrollo ignorarla no se notaría: aquí se prueba con otros valores.

#include "mz/core/arena.h"
#include "mz/core/offset_allocator.h"
#include "mz/core/region.h"
#include "mz/gpu/block_space.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

using mz::core::allocation;
using mz::core::arena;
using mz::core::region;
using mz::gpu::block_space;
using mz::gpu::resource_kind;

constexpr std::uint32_t kib = std::uint32_t{1} << 10U;
constexpr std::uint32_t mib = std::uint32_t{1} << 20U;

arena make_arena() {
    auto created = region::create("bloques", std::size_t{256} * kib);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    return arena{std::move(created).value()};
}

VkMemoryRequirements needs(VkDeviceSize size, VkDeviceSize alignment) {
    return {.size = size, .alignment = alignment, .memoryTypeBits = 1};
}

TEST(BlockSpaceTest, RespectsTheAlignmentOfEachResource) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "prueba", .m_size = mib, .m_max_resources = 8}, 1};

    EXPECT_EQ(space.place(needs(100, 64), resource_kind::buffer).m_offset, 0U);
    EXPECT_EQ(space.place(needs(100, 64), resource_kind::buffer).m_offset, 128U);
    EXPECT_EQ(space.place(needs(5000, 4096), resource_kind::image).m_offset, 4096U);
}

// Con granularidad 1, como en la UHD 620, una imagen no ocupa nada de más.
TEST(BlockSpaceTest, WithGranularityOneNothingIsPadded) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "prueba", .m_size = mib, .m_max_resources = 8}, 1};

    EXPECT_EQ(space.place(needs(160, 16), resource_kind::image).m_size, 160U);
    EXPECT_EQ(space.place(needs(160, 16), resource_kind::buffer).m_offset, 160U);
}

TEST(BlockSpaceTest, AnImageStartsInItsOwnPage) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "prueba", .m_size = mib, .m_max_resources = 8}, 1024};

    EXPECT_EQ(space.place(needs(100, 16), resource_kind::buffer).m_offset, 0U);
    // La alineación pide solo 256, pero el buffer ocupa la primera página de 1024.
    EXPECT_EQ(space.place(needs(100, 256), resource_kind::image).m_offset, 1024U);
}

TEST(BlockSpaceTest, AnImageEndsItsLastPage) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "prueba", .m_size = mib, .m_max_resources = 8}, 1024};

    EXPECT_EQ(space.place(needs(1500, 256), resource_kind::image).m_offset, 0U);
    EXPECT_EQ(space.place(needs(100, 16), resource_kind::buffer).m_offset, 2048U);
}

// Entre buffers la granularidad no cuenta: van pegados.
TEST(BlockSpaceTest, BuffersAreNotPadded) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "prueba", .m_size = mib, .m_max_resources = 8}, 1024};

    EXPECT_EQ(space.place(needs(160, 16), resource_kind::buffer).m_offset, 0U);
    EXPECT_EQ(space.place(needs(160, 16), resource_kind::buffer).m_offset, 160U);
}

TEST(BlockSpaceTest, CountsItsUseAndItsPeak) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "prueba", .m_size = mib, .m_max_resources = 8}, 1};
    EXPECT_EQ(space.name(), "prueba");
    EXPECT_EQ(space.capacity(), mib);

    const allocation first = space.place(needs(1024, 16), resource_kind::buffer);
    const allocation second = space.place(needs(2048, 16), resource_kind::buffer);
    EXPECT_EQ(space.used(), 3072U);
    EXPECT_EQ(space.resource_count(), 2U);

    space.free(first);
    space.free(second);
    EXPECT_EQ(space.used(), 0U);
    EXPECT_EQ(space.resource_count(), 0U);
    EXPECT_EQ(space.peak(), 3072U);
}

// --- Lleno, aborta ---

TEST(BlockSpaceDeathTest, AFullBlockAbortsWithItsNameAndItsPeak) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "chico", .m_size = 4 * kib, .m_max_resources = 8}, 1};
    static_cast<void>(space.place(needs(3072, 16), resource_kind::buffer));

    EXPECT_DEATH(static_cast<void>(space.place(needs(2048, 16), resource_kind::buffer)),
                 "\"chico\".*2048 bytes.*3072 de 4096.*pico 3072");
}

TEST(BlockSpaceDeathTest, TooManyResourcesAbort) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "pocos", .m_size = 4 * kib, .m_max_resources = 1}, 1};
    static_cast<void>(space.place(needs(16, 16), resource_kind::buffer));

    EXPECT_DEATH(static_cast<void>(space.place(needs(16, 16), resource_kind::buffer)),
                 "\"pocos\".*1 de 1 recursos");
}

// Vulkan mide en 64 bits y el reparto en 32: lo que no cabe en 32 no se recorta.
TEST(BlockSpaceDeathTest, ASizeOver4GibAborts) {
    arena memory = make_arena();
    block_space space{memory, {.m_name = "chico", .m_size = 4 * kib, .m_max_resources = 8}, 1};

    constexpr VkDeviceSize over_4_gib = (VkDeviceSize{1} << 32U) + 16;
    EXPECT_DEATH(static_cast<void>(space.place(needs(over_4_gib, 16), resource_kind::buffer)),
                 "\"chico\"");
    EXPECT_DEATH(
        static_cast<void>(space.place(needs(16, VkDeviceSize{1} << 32U), resource_kind::buffer)),
        "\"chico\"");
}

// --- Propiedades ---

struct placed {
    allocation m_place;
    VkMemoryRequirements m_needs;
    resource_kind m_kind;
};

// La regla de la especificación (Buffer-Image Granularity): el final del recurso de abajo y el
// comienzo del de arriba caen en páginas distintas si uno es lineal y el otro no.
bool share_a_page(const placed &a, const placed &b, VkDeviceSize granularity) {
    const placed &low = a.m_place.m_offset < b.m_place.m_offset ? a : b;
    const placed &high = a.m_place.m_offset < b.m_place.m_offset ? b : a;
    const VkDeviceSize low_end = low.m_place.m_offset + low.m_needs.size - 1;
    return low_end / granularity >= high.m_place.m_offset / granularity;
}

TEST(BlockSpaceProperty, NeighboursNeverShareAPageNorOverlap) {
    mz::test::property_rng rng;
    for (const VkDeviceSize granularity :
         {VkDeviceSize{1}, VkDeviceSize{64}, VkDeviceSize{1024}, VkDeviceSize{65'536}}) {
        arena memory = make_arena();
        block_space space{
            memory, {.m_name = "prueba", .m_size = 64 * mib, .m_max_resources = 64}, granularity};
        std::vector<placed> alive;

        for (int step = 0; step < 400; ++step) {
            // Con 64 recursos de hasta 128 KiB siempre queda lugar en 64 MiB.
            const bool must_free = alive.size() == 64;
            if (must_free || (!alive.empty() && rng.next_u32() % 3 == 0)) {
                const std::size_t index = rng.next_u32() % alive.size();
                space.free(alive[index].m_place);
                alive[index] = alive.back();
                alive.pop_back();
                continue;
            }
            const resource_kind kind =
                rng.next_u32() % 2 == 0 ? resource_kind::buffer : resource_kind::image;
            const VkMemoryRequirements wanted =
                needs(1 + (rng.next_u32() % (128 * kib)), VkDeviceSize{1} << (rng.next_u32() % 17));
            const placed added{
                .m_place = space.place(wanted, kind), .m_needs = wanted, .m_kind = kind};

            ASSERT_EQ(added.m_place.m_offset % wanted.alignment, 0U);
            ASSERT_GE(added.m_place.m_size, wanted.size);
            for (const placed &other : alive) {
                ASSERT_FALSE(share_a_page(added, other, 1)) << "se pisan";
                if (other.m_kind != kind) {
                    ASSERT_FALSE(share_a_page(added, other, granularity))
                        << "comparten una página de " << granularity;
                }
            }
            alive.push_back(added);
        }
    }
}

} // namespace
