// La memoria de la GPU sobre lavapipe, por las dos rutas. Los errores de la validación abortan;
// los warnings se cuentan.

#include "fake_loader.h"
#include "gpu_test.h"
#include "memory_test.h"

#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/init_error.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/requirements.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace {

using mz::gpu::allocator;
using mz::gpu::buffer;
using mz::gpu::image;
using mz::gpu::image_info;
using mz::gpu::init_error;
using mz::gpu::init_failure;
using mz::gpu::piece;
using mz::gpu::route_request;
using mz::gpu::upload_route;
using mz::gpu::validation_warnings;

class AllocatorTest : public MemoryTest {};
class AllocatorDeathTest : public MemoryTest {};

constexpr image_info color_target{.m_format = VK_FORMAT_R8G8B8A8_SRGB,
                                  .m_extent = {.width = 64, .height = 36},
                                  .m_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                             VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
constexpr image_info depth_target{.m_format = mz::gpu::depth_format,
                                  .m_extent = {.width = 64, .height = 36},
                                  .m_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT};

bool is_zero(std::byte value) { return value == std::byte{0}; }

// El error de crear el allocator, cuando se espera que falle.
init_error failure_of_allocator(route_request request = route_request::automatic) {
    const vulkan_setup vulkan;
    const mz::gpu::device gpu = created(vulkan);
    mz::core::arena bookkeeping = bookkeeping_arena();
    const auto made = allocator::create(vulkan.m_instance, gpu, bookkeeping, small_sizes, request);
    if (made) {
        give_up("Se esperaba que el allocator fallara.");
    }
    return made.error();
}

// --- Los bloques ---

// El criterio del ticket: cuántas asignaciones hay no depende de cuántos recursos se creen.
TEST_F(AllocatorTest, TheDirectRouteMakesThreeAllocations) {
    memory_setup setup;
    EXPECT_EQ(setup.m_memory.route(), upload_route::direct);

    const buffer mesh = setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    const image target = setup.m_memory.create_image(color_target);
    const piece cut = setup.m_memory.allocate_piece(320, 32);
    EXPECT_EQ(calls_made().m_memories.size(), 3U);

    setup.m_memory.free_piece(cut);
    setup.m_memory.destroy(target);
    setup.m_memory.destroy(mesh);
}

TEST_F(AllocatorTest, TheStagingRouteMakesFourAllocations) {
    memory_setup setup{route_request::force_staging};
    EXPECT_EQ(setup.m_memory.route(), upload_route::staging);

    const buffer mesh = setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    EXPECT_EQ(calls_made().m_memories.size(), 4U);
    setup.m_memory.destroy(mesh);
}

// La CPU escribe lo de cada frame por las dos rutas: siempre está mapeado, y tocado entero.
TEST_F(AllocatorTest, TheFrameMemoryIsMappedInBothRoutes) {
    for (const route_request request : both_routes) {
        const memory_setup setup{request};
        const mz::gpu::buffer_range &memory = setup.m_memory.frame_memory();
        EXPECT_NE(memory.m_handle, VK_NULL_HANDLE);
        EXPECT_EQ(memory.m_offset, 0U);
        // Un tramo por frame en vuelo.
        EXPECT_EQ(memory.m_size, small_sizes.m_frame * mz::gpu::frames_in_flight);
        if (memory.m_mapped == nullptr) {
            FAIL() << "La CPU tiene que poder escribir lo de cada frame.";
        }
        EXPECT_TRUE(std::ranges::all_of(std::span{memory.m_mapped, memory.m_size}, is_zero));
    }
}

// Una GPU que pide alinear los datos sueltos (storage) más que los uniformes.
VKAPI_ATTR void VKAPI_CALL storage_aligned_to_128(VkPhysicalDevice gpu,
                                                  VkPhysicalDeviceProperties *properties) {
    fake_loader::real<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties")(
        gpu, properties);
    properties->limits.minUniformBufferOffsetAlignment = 64;
    properties->limits.minStorageBufferOffsetAlignment = 128;
}

// Una GPU que no pide nada: los datos igual tienen que quedar alineados para la CPU.
VKAPI_ATTR void VKAPI_CALL nothing_aligned(VkPhysicalDevice gpu,
                                           VkPhysicalDeviceProperties *properties) {
    fake_loader::real<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties")(
        gpu, properties);
    properties->limits.minUniformBufferOffsetAlignment = 1;
    properties->limits.minStorageBufferOffsetAlignment = 1;
}

TEST_F(AllocatorTest, TheFrameAlignmentIsTheLargestTheGpuAsksFor) {
    fake_loader::replace("vkGetPhysicalDeviceProperties", &storage_aligned_to_128);
    const memory_setup setup;
    EXPECT_EQ(setup.m_memory.frame_alignment(), 128U);
}

TEST_F(AllocatorTest, TheFrameAlignmentFitsAVec4EvenIfTheGpuAsksForNothing) {
    fake_loader::replace("vkGetPhysicalDeviceProperties", &nothing_aligned);
    const memory_setup setup;
    EXPECT_EQ(setup.m_memory.frame_alignment(), 16U);
}

// Con los tamaños del juego, que son los que vienen por defecto.
TEST_F(AllocatorTest, TheSizesOfTheGameFitInItsBookkeeping) {
    const vulkan_setup vulkan;
    const mz::gpu::device gpu = created(vulkan);
    auto region = mz::core::region::create("memoria de la GPU", allocator::bookkeeping_size);
    if (!region) {
        FAIL() << "No se pudo crear la región.";
    }
    mz::core::arena bookkeeping{std::move(region).value()};

    const auto memory = allocator::create(vulkan.m_instance, gpu, bookkeeping);
    if (!memory) {
        FAIL() << memory.error().m_name;
    }
    EXPECT_EQ(memory.value().permanent().capacity(), 16U * 1024U * kib);
    EXPECT_EQ(memory.value().pieces().capacity(), 32U * 1024U * kib);
    EXPECT_EQ(memory.value().frame_memory().m_size,
              std::size_t{8} * 1024U * kib * mz::gpu::frames_in_flight);
}

// En la ruta directa los toca la CPU; en la otra no los ve, y los llena la GPU.
TEST_F(AllocatorTest, TheGpuTouchesTheBlocksTheCpuCannotSee) {
    {
        const memory_setup direct;
    }
    EXPECT_EQ(calls_made().m_fills, 0U);

    {
        const memory_setup staging{route_request::force_staging};
    }
    EXPECT_EQ(calls_made().m_fills, 2U);
}

// El test ensucia la memoria al reservarla: si queda en cero hasta el final, se tocó entera.
TEST_F(AllocatorTest, TheBlocksAreTouchedWhole) {
    for (const route_request request : both_routes) {
        SCOPED_TRACE(request == route_request::automatic ? "directa" : "staging");
        calls_made() = {};
        memory_setup setup{request};
        const piece whole = setup.m_memory.allocate_piece(small_sizes.m_pieces, 16);
        if (whole.m_range.m_mapped != nullptr) {
            const std::span<const std::byte> bytes{whole.m_range.m_mapped, small_sizes.m_pieces};
            EXPECT_TRUE(std::ranges::all_of(bytes, is_zero));
        } else {
            for (const auto &[block, size] :
                 {std::pair{0U, small_sizes.m_permanent}, std::pair{1U, small_sizes.m_pieces}}) {
                EXPECT_TRUE(std::ranges::all_of(read_block(setup.m_gpu, block, 0, size), is_zero));
            }
        }
        setup.m_memory.free_piece(whole);
    }
}

// --- Los recursos ---

// El criterio del ticket: crear y soltar buffers e imágenes vecinos, sin un solo aviso.
TEST_F(AllocatorTest, CreatingAndDestroyingLeavesNoValidationMessages) {
    const std::uint32_t before = validation_warnings();
    for (const route_request request : both_routes) {
        memory_setup setup{request};
        allocator &memory = setup.m_memory;
        const buffer first = memory.create_buffer(100, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        const image color = memory.create_image(color_target);
        const buffer second = memory.create_buffer(100, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        const image depth = memory.create_image(depth_target);
        EXPECT_EQ(memory.permanent().resource_count(), 4U);

        // En otro orden, para que los lugares vuelvan a usarse.
        memory.destroy(color);
        const buffer third = memory.create_buffer(100, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        memory.destroy(first);
        memory.destroy(depth);
        memory.destroy(third);
        memory.destroy(second);
        EXPECT_EQ(memory.permanent().used(), 0U);
        EXPECT_GT(memory.permanent().peak(), 0U);
    }
    EXPECT_EQ(validation_warnings(), before);
}

TEST_F(AllocatorTest, OnlyTheDirectRouteMapsTheBuffers) {
    for (const route_request request : both_routes) {
        memory_setup setup{request};
        const bool is_direct = setup.m_memory.route() == upload_route::direct;
        const buffer mesh = setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        const piece cut = setup.m_memory.allocate_piece(320, 32);

        EXPECT_EQ(mesh.m_range.m_size, 1024U);
        EXPECT_EQ(mesh.m_range.m_offset, 0U);
        EXPECT_EQ(mesh.m_range.m_mapped != nullptr, is_direct);
        EXPECT_EQ(cut.m_range.m_mapped != nullptr, is_direct);
        // Y el staging existe solo en la otra.
        EXPECT_EQ(setup.m_memory.staging().m_handle == VK_NULL_HANDLE, is_direct);
        EXPECT_EQ(setup.m_memory.staging().m_size, is_direct ? 0U : small_sizes.m_staging);

        setup.m_memory.free_piece(cut);
        setup.m_memory.destroy(mesh);
    }
}

// Cortar no llama al driver: los pedazos son tramos de un mismo VkBuffer.
TEST_F(AllocatorTest, PiecesAreRangesOfOneBuffer) {
    memory_setup setup;
    const std::uint32_t buffers_before = calls_made().m_buffers;
    const piece first = setup.m_memory.allocate_piece(100, 32);
    const piece second = setup.m_memory.allocate_piece(100, 32);

    EXPECT_EQ(calls_made().m_buffers, buffers_before);
    EXPECT_EQ(first.m_range.m_handle, second.m_range.m_handle);
    EXPECT_EQ(first.m_range.m_offset, 0U);
    EXPECT_EQ(second.m_range.m_offset, 128U);
    EXPECT_EQ(second.m_range.m_mapped - first.m_range.m_mapped, 128);
    EXPECT_EQ(setup.m_memory.pieces().resource_count(), 2U);

    setup.m_memory.free_piece(first);
    setup.m_memory.free_piece(second);
}

TEST_F(AllocatorTest, MovingLeavesTheSourceEmpty) {
    memory_setup setup;
    const buffer mesh = setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

    allocator moved = std::move(setup.m_memory);
    EXPECT_EQ(moved.permanent().resource_count(), 1U);
    moved.destroy(mesh);
    // Al terminar se destruyen los dos: si el origen no quedara vacío, la validación abortaría
    // por liberar dos veces los bloques.
}

// --- Lo que puede faltar en la máquina de quien juega ---

// Una GPU que no puede guardar imágenes donde guarda buffers.
VKAPI_ATTR void VKAPI_CALL images_fit_nowhere(VkDevice device,
                                              const VkDeviceImageMemoryRequirements *info,
                                              VkMemoryRequirements2 *needs) {
    fake_loader::real<PFN_vkGetDeviceImageMemoryRequirements>("vkGetDeviceImageMemoryRequirements")(
        device, info, needs);
    needs->memoryRequirements.memoryTypeBits = 0;
}

TEST_F(AllocatorTest, WithoutASharedMemoryTypeSaysWhatIsMissing) {
    fake_loader::replace("vkGetDeviceImageMemoryRequirements", &images_fit_nowhere);

    const init_error error = failure_of_allocator();
    EXPECT_EQ(error.m_failure, init_failure::no_suitable_gpu);
    EXPECT_EQ(error.m_name, mz::gpu::shared_memory_requirement);
    std::array<char, 512> message{};
    const std::string_view text = describe(error, message);
    EXPECT_NE(text.find("llvmpipe"), std::string_view::npos) << text;
    EXPECT_NE(text.find(mz::gpu::shared_memory_requirement), std::string_view::npos) << text;
}

// Falla cada bloque por turno. Lo que ya se había creado se libera: si no, la validación
// abortaría al destruir el dispositivo.
TEST_F(AllocatorTest, WithoutMemoryNamesTheCallThatFailed) {
    for (const std::uint32_t failing : {1U, 2U, 3U, 4U}) {
        calls_made() = {};
        calls_made().m_failing_allocation = failing;
        const init_error error = failure_of_allocator(route_request::force_staging);
        EXPECT_EQ(error.m_failure, init_failure::call_failed);
        EXPECT_EQ(error.m_name, "vkAllocateMemory");
        EXPECT_EQ(error.m_result, VK_ERROR_OUT_OF_DEVICE_MEMORY);
    }
}

// --- Los errores del programador ---

TEST_F(AllocatorDeathTest, AFullBlockAbortsWithItsNameAndItsPeak) {
    EXPECT_DEATH(
        {
            memory_setup setup;
            static_cast<void>(setup.m_memory.allocate_piece(200'000, 16));
            static_cast<void>(setup.m_memory.allocate_piece(100'000, 16));
        },
        "\"pedazos\".*pico 200000");
    EXPECT_DEATH(
        {
            memory_setup setup;
            static_cast<void>(
                setup.m_memory.create_buffer(2'000'000, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT));
        },
        "\"permanente\" sin lugar");
}

TEST_F(AllocatorDeathTest, DestroyingItWithResourcesAborts) {
    EXPECT_DEATH(
        {
            memory_setup setup;
            static_cast<void>(
                setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT));
        },
        "sin soltar: 1 recursos permanentes y 0 pedazos");
    EXPECT_DEATH(
        {
            memory_setup setup;
            static_cast<void>(setup.m_memory.allocate_piece(320, 32));
        },
        "sin soltar: 0 recursos permanentes y 1 pedazos");
}

TEST_F(AllocatorDeathTest, DestroyingTwiceAborts) {
    EXPECT_DEATH(
        {
            memory_setup setup;
            const buffer mesh =
                setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            setup.m_memory.destroy(mesh);
            setup.m_memory.destroy(mesh);
        },
        "offset_allocator \"permanente\"");
}

TEST_F(AllocatorDeathTest, AUsageTheBlocksWereNotPlannedForAborts) {
    EXPECT_DEATH(
        {
            memory_setup setup;
            static_cast<void>(
                setup.m_memory.create_buffer(1024, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT));
        },
        "block_buffer_usage");
}

// Un formato de profundidad que esta GPU guarda en otro tipo de memoria.
VKAPI_ATTR void VKAPI_CALL image_in_another_type(VkDevice device, VkImage made,
                                                 VkMemoryRequirements *needs) {
    fake_loader::real<PFN_vkGetImageMemoryRequirements>("vkGetImageMemoryRequirements")(
        device, made, needs);
    needs->memoryTypeBits = 0b10;
}

TEST_F(AllocatorDeathTest, AnImageThatDoesNotFitTheMemoryTypeAborts) {
    fake_loader::replace("vkGetImageMemoryRequirements", &image_in_another_type);
    EXPECT_DEATH(
        {
            memory_setup setup;
            static_cast<void>(setup.m_memory.create_image(color_target));
        },
        "no se puede guardar en el bloque permanente");
}

} // namespace
