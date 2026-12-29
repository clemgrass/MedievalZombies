// La elección de la ruta de subida y de los tipos de memoria, sin Vulkan: con lo que reportan
// GPUs reales (la UHD 620 y lavapipe, copiado de vulkaninfo) y GPUs dedicadas de prueba.

#include "mz/gpu/memory_plan.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <initializer_list>
#include <optional>

namespace {

using mz::gpu::memory_needs;
using mz::gpu::memory_plan;
using mz::gpu::plan_memory;
using mz::gpu::route_request;
using mz::gpu::upload_route;

constexpr VkDeviceSize mib = VkDeviceSize{1} << 20U;
constexpr VkDeviceSize gib = VkDeviceSize{1} << 30U;

constexpr VkMemoryPropertyFlags local = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
// Visible desde la CPU y coherente: lo que la CPU escribe no necesita un flush.
constexpr VkMemoryPropertyFlags visible =
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
constexpr VkMemoryPropertyFlags cached = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

constexpr std::uint32_t every_type = 0xFFFF'FFFF;
constexpr memory_needs no_limits{.m_block_types = every_type, .m_upload_types = every_type};

struct heap {
    VkDeviceSize m_size;
    bool m_is_local;
};

VkPhysicalDeviceMemoryProperties memory_of(std::initializer_list<heap> heaps,
                                           std::initializer_list<VkMemoryType> types) {
    VkPhysicalDeviceMemoryProperties memory{};
    for (const heap &each : heaps) {
        memory.memoryHeaps[memory.memoryHeapCount++] = {
            .size = each.m_size,
            .flags = each.m_is_local ? VkMemoryHeapFlags{VK_MEMORY_HEAP_DEVICE_LOCAL_BIT}
                                     : VkMemoryHeapFlags{0}};
    }
    for (const VkMemoryType &each : types) {
        memory.memoryTypes[memory.memoryTypeCount++] = each;
    }
    return memory;
}

// Un solo heap, que es la RAM. Los tipos 3 a 5 repiten las banderas de los tres primeros, pero
// no admiten recursos comunes.
VkPhysicalDeviceMemoryProperties uhd_620() {
    return memory_of({{.m_size = 5739 * mib, .m_is_local = true}},
                     {{.propertyFlags = local, .heapIndex = 0},
                      {.propertyFlags = local | visible, .heapIndex = 0},
                      {.propertyFlags = local | visible | cached, .heapIndex = 0},
                      {.propertyFlags = local, .heapIndex = 0},
                      {.propertyFlags = local | visible, .heapIndex = 0},
                      {.propertyFlags = local | visible | cached, .heapIndex = 0}});
}

VkPhysicalDeviceMemoryProperties lavapipe() {
    return memory_of({{.m_size = 7652 * mib, .m_is_local = true}},
                     {{.propertyFlags = local | visible | cached, .heapIndex = 0}});
}

// Una dedicada sin ReBAR: la CPU ve solo una ventana de 256 MiB de la VRAM, en su propio heap.
VkPhysicalDeviceMemoryProperties dedicated() {
    return memory_of({{.m_size = 8 * gib, .m_is_local = true},
                      {.m_size = 16 * gib, .m_is_local = false},
                      {.m_size = 256 * mib, .m_is_local = true}},
                     {{.propertyFlags = local, .heapIndex = 0},
                      {.propertyFlags = visible, .heapIndex = 1},
                      {.propertyFlags = local | visible, .heapIndex = 2},
                      {.propertyFlags = visible | cached, .heapIndex = 1}});
}

// La misma con ReBAR: la CPU ve toda la VRAM.
VkPhysicalDeviceMemoryProperties dedicated_with_rebar() {
    return memory_of(
        {{.m_size = 8 * gib, .m_is_local = true}, {.m_size = 16 * gib, .m_is_local = false}},
        {{.propertyFlags = local, .heapIndex = 0},
         {.propertyFlags = visible, .heapIndex = 1},
         {.propertyFlags = local | visible, .heapIndex = 0},
         {.propertyFlags = visible | cached, .heapIndex = 1}});
}

// Una dedicada vieja, sin ningún tipo local que la CPU vea.
VkPhysicalDeviceMemoryProperties dedicated_without_window() {
    return memory_of(
        {{.m_size = 2 * gib, .m_is_local = true}, {.m_size = 8 * gib, .m_is_local = false}},
        {{.propertyFlags = local, .heapIndex = 0}, {.propertyFlags = visible, .heapIndex = 1}});
}

void expect_direct(const std::optional<memory_plan> &plan, std::uint32_t block_type) {
    if (!plan) {
        FAIL() << "No hay un plan.";
    }
    EXPECT_EQ(plan->m_route, upload_route::direct);
    EXPECT_EQ(plan->m_block_type, block_type);
    // Lo de cada frame va en la misma memoria: la CPU la escribe, y es la rápida para la GPU.
    EXPECT_EQ(plan->m_upload_type, block_type);
}

void expect_staging(const std::optional<memory_plan> &plan, std::uint32_t block_type,
                    std::uint32_t upload_type) {
    if (!plan) {
        FAIL() << "No hay un plan.";
    }
    EXPECT_EQ(plan->m_route, upload_route::staging);
    EXPECT_EQ(plan->m_block_type, block_type);
    EXPECT_EQ(plan->m_upload_type, upload_type);
}

// El tipo 1 y no el 2: la CPU solo escribe en los bloques, así que no necesita la caché.
TEST(MemoryPlanTest, TheUhd620WritesDirectly) {
    expect_direct(plan_memory(uhd_620(), no_limits, route_request::automatic), 1);
}

TEST(MemoryPlanTest, LavapipeWritesDirectly) {
    expect_direct(plan_memory(lavapipe(), no_limits, route_request::automatic), 0);
}

// Existe un tipo local y visible, pero es la ventana de 256 MiB: no es la memoria principal.
TEST(MemoryPlanTest, ADedicatedGpuUsesStaging) {
    expect_staging(plan_memory(dedicated(), no_limits, route_request::automatic), 0, 1);
}

TEST(MemoryPlanTest, ADedicatedGpuWithRebarWritesDirectly) {
    expect_direct(plan_memory(dedicated_with_rebar(), no_limits, route_request::automatic), 2);
}

TEST(MemoryPlanTest, ADedicatedGpuWithoutAVisibleWindowUsesStaging) {
    expect_staging(plan_memory(dedicated_without_window(), no_limits, route_request::automatic), 0,
                   1);
}

// Así corren los tests la ruta de staging en lavapipe, que tiene un solo tipo para todo.
TEST(MemoryPlanTest, StagingCanBeForced) {
    expect_staging(plan_memory(lavapipe(), no_limits, route_request::force_staging), 0, 0);
    expect_staging(plan_memory(uhd_620(), no_limits, route_request::force_staging), 0, 1);
}

// --- Los tipos que admiten los recursos ---

// Las banderas no bastan: si los recursos no admiten los tipos 0 a 2, no se usan.
TEST(MemoryPlanTest, SkipsTheTypesTheResourcesDoNotAllow) {
    const memory_needs last_three{.m_block_types = 0b111000, .m_upload_types = every_type};
    expect_direct(plan_memory(uhd_620(), last_three, route_request::automatic), 4);
}

// ReBAR, pero la profundidad no puede ir en el tipo visible: hay que copiar.
TEST(MemoryPlanTest, UsesStagingIfTheResourcesDoNotAllowTheVisibleType) {
    const memory_needs only_local{.m_block_types = 0b0001, .m_upload_types = every_type};
    expect_staging(plan_memory(dedicated_with_rebar(), only_local, route_request::automatic), 0, 1);
}

// Lo mismo si el que no puede ir en el tipo visible es el buffer que la CPU escribe cada frame.
TEST(MemoryPlanTest, UsesStagingIfTheFrameMemoryDoesNotAllowTheVisibleType) {
    const memory_needs only_ram{.m_block_types = every_type, .m_upload_types = 0b1010};
    expect_staging(plan_memory(dedicated_with_rebar(), only_ram, route_request::automatic), 0, 1);
}

// El orden de los heaps no dice nada: aquí la ventana de 256 MiB va antes que la VRAM.
TEST(MemoryPlanTest, TheWindowIsNotTheMainMemoryEvenIfItComesFirst) {
    const VkPhysicalDeviceMemoryProperties window_first = memory_of(
        {{.m_size = 256 * mib, .m_is_local = true}, {.m_size = 8 * gib, .m_is_local = true}},
        {{.propertyFlags = local, .heapIndex = 1},
         {.propertyFlags = visible, .heapIndex = 0},
         {.propertyFlags = local | visible, .heapIndex = 0}});
    expect_staging(plan_memory(window_first, no_limits, route_request::automatic), 0, 1);
}

// El heap principal se elige entre los que sirven: si la VRAM grande no admite los recursos,
// queda la ventana.
TEST(MemoryPlanTest, TheMainHeapIsTheLargestUsableOne) {
    const memory_needs only_window{.m_block_types = 0b0100, .m_upload_types = every_type};
    expect_direct(plan_memory(dedicated(), only_window, route_request::automatic), 2);
}

TEST(MemoryPlanTest, TheStagingTypeIsOneItsBufferAllows) {
    const memory_needs cached_staging{.m_block_types = every_type, .m_upload_types = 0b1000};
    expect_staging(plan_memory(dedicated(), cached_staging, route_request::automatic), 0, 3);
}

TEST(MemoryPlanTest, WithoutALocalTypeForTheResourcesThereIsNoPlan) {
    const memory_needs only_ram{.m_block_types = 0b1010, .m_upload_types = every_type};
    EXPECT_FALSE(plan_memory(dedicated(), only_ram, route_request::automatic).has_value());
}

TEST(MemoryPlanTest, WithoutAVisibleTypeForTheStagingThereIsNoPlan) {
    const memory_needs no_staging{.m_block_types = every_type, .m_upload_types = 0b0001};
    EXPECT_FALSE(plan_memory(dedicated(), no_staging, route_request::automatic).has_value());
}

} // namespace
