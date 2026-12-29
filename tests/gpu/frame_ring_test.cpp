// El reparto del anillo por frame, sin Vulkan: la memoria es un arreglo de la CPU, y el VkBuffer,
// nulo. La UHD 620 pide alinear los uniformes a 64 y lavapipe a 16: aquí se prueba con más.

#include "mz/gpu/allocator.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/frame_ring.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

using mz::gpu::buffer_range;
using mz::gpu::frame_ring;
using mz::gpu::frames_in_flight;

constexpr VkDeviceSize slot_size = 1024;

// La memoria de un anillo de prueba, con un tramo de slot_size por frame en vuelo.
struct ring_memory {
    std::vector<std::byte> m_bytes =
        std::vector<std::byte>(static_cast<std::size_t>(slot_size) * frames_in_flight);

    [[nodiscard]] buffer_range whole() {
        return {.m_handle = VK_NULL_HANDLE,
                .m_offset = 0,
                .m_size = m_bytes.size(),
                .m_mapped = m_bytes.data()};
    }
};

bool overlap(const buffer_range &a, const buffer_range &b) {
    return a.m_offset < b.m_offset + b.m_size && b.m_offset < a.m_offset + a.m_size;
}

TEST(FrameRingTest, EachFrameWritesInItsOwnSlot) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    EXPECT_EQ(ring.capacity(), slot_size);

    // Cuatro frames con dos slots: cada uno vuelve al comienzo del suyo, no sigue de largo.
    for (std::uint32_t number = 0; number < 2 * frames_in_flight; ++number) {
        const std::uint32_t slot = number % frames_in_flight;
        ring.begin_frame(slot);
        const buffer_range first = ring.allocate(100);
        ring.end_frame();
        EXPECT_EQ(first.m_offset, slot * slot_size);
        EXPECT_EQ(first.m_size, 100U);
        EXPECT_EQ(first.m_mapped, memory.m_bytes.data() + first.m_offset);
    }
}

// Quien pide no tiene que acordarse de la alineación de la GPU.
TEST(FrameRingTest, AlwaysRespectsTheAlignmentOfTheGpu) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 256};
    ring.begin_frame(1);
    EXPECT_EQ(ring.allocate(1).m_offset, slot_size);
    EXPECT_EQ(ring.allocate(1).m_offset, slot_size + 256);
    // Pedir menos no la baja.
    EXPECT_EQ(ring.allocate(1, 16).m_offset, slot_size + 512);
}

TEST(FrameRingTest, ARequestCanAskForMoreAlignment) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 16};
    ring.begin_frame(0);
    static_cast<void>(ring.allocate(1));
    EXPECT_EQ(ring.allocate(1, 512).m_offset, 512U);
}

TEST(FrameRingTest, CountsItsUseAndItsPeak) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    ring.begin_frame(0);
    static_cast<void>(ring.allocate(10));
    static_cast<void>(ring.allocate(10));
    // El segundo empieza en 64.
    EXPECT_EQ(ring.used(), 74U);
    ring.end_frame();

    ring.begin_frame(1);
    EXPECT_EQ(ring.used(), 0U);
    static_cast<void>(ring.allocate(10));
    EXPECT_EQ(ring.peak(), 74U);
}

TEST(FrameRingTest, AFrameCanUseItsWholeSlot) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    ring.begin_frame(1);
    const buffer_range all = ring.allocate(slot_size);
    EXPECT_EQ(all.m_offset + all.m_size, memory.m_bytes.size());
}

// --- Los errores del programador ---

TEST(FrameRingDeathTest, AFullRingAbortsWithItsNameAndItsPeak) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    ring.begin_frame(0);
    static_cast<void>(ring.allocate(1000));
    EXPECT_DEATH(static_cast<void>(ring.allocate(100)),
                 "anillo por frame de la GPU lleno: pide 100 bytes.*usa 1000 de 1024, pico 1000");
}

// Un tamaño que al sumarse da la vuelta no parece caber.
TEST(FrameRingDeathTest, AHugeRequestAborts) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    ring.begin_frame(0);
    static_cast<void>(ring.allocate(1));
    EXPECT_DEATH(static_cast<void>(ring.allocate(std::numeric_limits<VkDeviceSize>::max() - 16)),
                 "lleno");
}

// Fuera del frame, la GPU puede estar leyendo el slot.
TEST(FrameRingDeathTest, WritingOutsideTheFrameAborts) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    EXPECT_DEATH(static_cast<void>(ring.allocate(1)), "fuera del frame");
    ring.begin_frame(0);
    ring.end_frame();
    EXPECT_DEATH(static_cast<void>(ring.allocate(1)), "fuera del frame");
}

TEST(FrameRingDeathTest, AFrameThatDoesNotCloseAborts) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    EXPECT_DEATH(ring.end_frame(), "sin begin_frame");
    ring.begin_frame(0);
    EXPECT_DEATH(ring.begin_frame(1), "sin cerrar");
}

TEST(FrameRingDeathTest, WrongArgumentsAbort) {
    ring_memory memory;
    frame_ring ring{memory.whole(), 64};
    EXPECT_DEATH(ring.begin_frame(frames_in_flight), "no existe");
    ring.begin_frame(0);
    EXPECT_DEATH(static_cast<void>(ring.allocate(0)), "0 bytes");
    EXPECT_DEATH(static_cast<void>(ring.allocate(1, 48)), "potencia de 2");
    EXPECT_DEATH(static_cast<void>(ring.allocate(1, 0)), "potencia de 2");
}

TEST(FrameRingDeathTest, AMemoryThatDoesNotSplitIntoAlignedSlotsAborts) {
    ring_memory memory;
    EXPECT_DEATH((frame_ring{memory.whole(), 2048}), "múltiplo");
    EXPECT_DEATH((frame_ring{memory.whole(), 48}), "potencia de 2");
}

// --- Propiedades ---

// El criterio del ticket: lo que escribe un frame nunca pisa lo que lee la GPU del anterior, ni
// otra cosa del mismo frame, y todo sale alineado.
TEST(FrameRingProperty, FramesInFlightNeverOverlap) {
    mz::test::property_rng rng;
    for (const VkDeviceSize minimum : {VkDeviceSize{16}, VkDeviceSize{64}, VkDeviceSize{256}}) {
        ring_memory memory;
        frame_ring ring{memory.whole(), minimum};
        // Lo que pidió cada frame en vuelo. Al volver a su slot, la GPU ya terminó con él.
        std::array<std::vector<buffer_range>, frames_in_flight> alive;

        for (std::uint32_t number = 0; number < 200; ++number) {
            const std::uint32_t slot = number % frames_in_flight;
            alive[slot].clear();
            ring.begin_frame(slot);
            // Tres pedidos caben siempre: en el peor caso, 3 × 256.
            for (int request = 0; request < 3; ++request) {
                const VkDeviceSize alignment = VkDeviceSize{1} << (rng.next_u32() % 9);
                const buffer_range made = ring.allocate(1 + (rng.next_u32() % 256), alignment);

                ASSERT_EQ(made.m_offset % std::max(alignment, minimum), 0U);
                ASSERT_LE(made.m_offset + made.m_size, memory.m_bytes.size());
                for (const std::vector<buffer_range> &frame : alive) {
                    for (const buffer_range &other : frame) {
                        ASSERT_FALSE(overlap(made, other)) << "frame " << number;
                    }
                }
                alive[slot].push_back(made);
            }
            ring.end_frame();
        }
    }
}

} // namespace
