#pragma once

// Lo que comparten los tests de allocator y de uploader: el allocator armado sobre lavapipe, por
// cualquiera de las dos rutas, y un registro de lo que le pidió a Vulkan.
//
// lavapipe tiene un solo tipo de memoria, que sirve para todo. Por eso la ruta de staging, la de
// una GPU dedicada, corre aquí entera cuando se la fuerza. Y sus bloques, que el allocator no
// mapea porque en esa ruta la CPU no los vería, el test sí los puede mapear para leer qué quedó.

#include "fake_loader.h"
#include "gpu_test.h"

#include "mz/core/arena.h"
#include "mz/core/region.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/gpu/memory_plan.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

inline constexpr std::uint32_t kib = std::uint32_t{1} << 10U;

// Bloques chicos: los tests no necesitan los del juego.
inline constexpr mz::gpu::allocator_sizes small_sizes{.m_permanent = 1024 * kib,
                                                      .m_pieces = 256 * kib,
                                                      .m_staging = 64 * kib,
                                                      .m_frame = 16 * kib,
                                                      .m_max_permanent = 16,
                                                      .m_max_pieces = 16};

// En lavapipe, automatic es la ruta directa.
inline constexpr std::array both_routes{mz::gpu::route_request::automatic,
                                        mz::gpu::route_request::force_staging};

// Lo que el allocator y el uploader le pidieron a Vulkan. Es del proceso, como el loader falso:
// MemoryTest lo vacía antes de cada test.
struct vulkan_calls {
    // En el orden en que se pidieron: permanente, pedazos, lo de cada frame y, si hay, staging.
    std::vector<VkDeviceMemory> m_memories;
    std::uint32_t m_buffers = 0;
    std::uint32_t m_fills = 0;
    std::uint32_t m_copies = 0;
    // Cuál asignación falla (1 es la primera); 0, ninguna.
    std::uint32_t m_failing_allocation = 0;
};

inline vulkan_calls &calls_made() {
    static vulkan_calls made;
    return made;
}

inline VKAPI_ATTR VkResult VKAPI_CALL
recorded_allocate_memory(VkDevice device, const VkMemoryAllocateInfo *info,
                         const VkAllocationCallbacks *callbacks, VkDeviceMemory *memory) {
    if (calls_made().m_memories.size() + 1 == calls_made().m_failing_allocation) {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    const VkResult result = fake_loader::real<PFN_vkAllocateMemory>("vkAllocateMemory")(
        device, info, callbacks, memory);
    calls_made().m_memories.push_back(*memory);
    // Vulkan no promete qué trae la memoria nueva, pero lavapipe la entrega en cero, y no se
    // notaría si el allocator no la tocara. Se ensucia entera.
    void *mapped = nullptr;
    if (fake_loader::real<PFN_vkMapMemory>("vkMapMemory")(device, *memory, 0, VK_WHOLE_SIZE, 0,
                                                          &mapped) != VK_SUCCESS) {
        give_up("vkMapMemory");
    }
    std::memset(mapped, 0xAB, info->allocationSize);
    fake_loader::real<PFN_vkUnmapMemory>("vkUnmapMemory")(device, *memory);
    return result;
}

inline VKAPI_ATTR VkResult VKAPI_CALL recorded_create_buffer(VkDevice device,
                                                             const VkBufferCreateInfo *info,
                                                             const VkAllocationCallbacks *callbacks,
                                                             VkBuffer *buffer) {
    ++calls_made().m_buffers;
    return fake_loader::real<PFN_vkCreateBuffer>("vkCreateBuffer")(device, info, callbacks, buffer);
}

inline VKAPI_ATTR void VKAPI_CALL recorded_fill(VkCommandBuffer commands, VkBuffer target,
                                                VkDeviceSize offset, VkDeviceSize size,
                                                std::uint32_t data) {
    ++calls_made().m_fills;
    fake_loader::real<PFN_vkCmdFillBuffer>("vkCmdFillBuffer")(commands, target, offset, size, data);
}

inline VKAPI_ATTR void VKAPI_CALL recorded_copy(VkCommandBuffer commands, VkBuffer source,
                                                VkBuffer target, std::uint32_t count,
                                                const VkBufferCopy *regions) {
    ++calls_made().m_copies;
    fake_loader::real<PFN_vkCmdCopyBuffer>("vkCmdCopyBuffer")(commands, source, target, count,
                                                              regions);
}

// La base de los tests: el loader falso, con el registro vacío.
class MemoryTest : public FakeLoaderTest {
protected:
    void SetUp() override {
        FakeLoaderTest::SetUp();
        calls_made() = {};
        fake_loader::replace("vkAllocateMemory", &recorded_allocate_memory);
        fake_loader::replace("vkCreateBuffer", &recorded_create_buffer);
        fake_loader::replace("vkCmdFillBuffer", &recorded_fill);
        fake_loader::replace("vkCmdCopyBuffer", &recorded_copy);
    }
};

inline mz::core::arena bookkeeping_arena() {
    auto made = mz::core::region::create("memoria de la GPU", std::size_t{64} * kib);
    if (!made) {
        give_up("No se pudo crear la región.");
    }
    return mz::core::arena{std::move(made).value()};
}

inline mz::gpu::allocator created(const vulkan_setup &vulkan, const mz::gpu::device &gpu,
                                  mz::core::arena &bookkeeping,
                                  const mz::gpu::allocator_sizes &sizes,
                                  mz::gpu::route_request request) {
    auto made = mz::gpu::allocator::create(vulkan.m_instance, gpu, bookkeeping, sizes, request);
    if (!made) {
        give_up(made.error().m_name);
    }
    return std::move(made).value();
}

// La cadena entera hasta el allocator. Se destruye en orden inverso.
struct memory_setup {
    explicit memory_setup(mz::gpu::route_request request = mz::gpu::route_request::automatic,
                          const mz::gpu::allocator_sizes &sizes = small_sizes)
        : m_memory(created(m_vulkan, m_gpu, m_bookkeeping, sizes, request)) {}

    vulkan_setup m_vulkan;
    mz::gpu::device m_gpu = created(m_vulkan);
    mz::core::arena m_bookkeeping = bookkeeping_arena();
    mz::gpu::allocator m_memory;
};

// Graba con `record`, lo envía y espera a que la GPU termine. Lo que copió queda visible para la
// CPU.
template <typename Record> void run_on_gpu(const mz::gpu::device &gpu, Record record) {
    const mz::gpu::device_functions &vk = gpu.functions();
    const auto check = [](VkResult result, std::string_view call) {
        if (result != VK_SUCCESS) {
            give_up(call);
        }
    };

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.queueFamilyIndex = gpu.queue_family();
    VkCommandPool pool = VK_NULL_HANDLE;
    check(vk.vkCreateCommandPool(gpu.handle(), &pool_info, nullptr, &pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo commands_info{};
    commands_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commands_info.commandPool = pool;
    commands_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands_info.commandBufferCount = 1;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    check(vk.vkAllocateCommandBuffers(gpu.handle(), &commands_info, &commands),
          "vkAllocateCommandBuffers");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vk.vkBeginCommandBuffer(commands, &begin), "vkBeginCommandBuffer");

    record(commands);

    VkMemoryBarrier2 to_cpu{};
    to_cpu.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    to_cpu.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    to_cpu.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    to_cpu.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    to_cpu.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &to_cpu;
    vk.vkCmdPipelineBarrier2(commands, &dependency);
    check(vk.vkEndCommandBuffer(commands), "vkEndCommandBuffer");

    VkCommandBufferSubmitInfo submitted{};
    submitted.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    submitted.commandBuffer = commands;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &submitted;
    check(vk.vkQueueSubmit2(gpu.queue(), 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit2");
    check(vk.vkDeviceWaitIdle(gpu.handle()), "vkDeviceWaitIdle");
    vk.vkDestroyCommandPool(gpu.handle(), pool, nullptr);
}

// Los bytes de un bloque que el allocator no mapeó. `block` es su posición en m_memories.
inline std::vector<std::byte> read_block(const mz::gpu::device &gpu, std::size_t block,
                                         VkDeviceSize offset, std::size_t size) {
    void *mapped = nullptr;
    if (gpu.functions().vkMapMemory(gpu.handle(), calls_made().m_memories[block], 0, VK_WHOLE_SIZE,
                                    0, &mapped) != VK_SUCCESS) {
        give_up("vkMapMemory");
    }
    const std::span<const std::byte> bytes{static_cast<const std::byte *>(mapped) + offset, size};
    std::vector<std::byte> copy{bytes.begin(), bytes.end()};
    fake_loader::real<PFN_vkUnmapMemory>("vkUnmapMemory")(gpu.handle(),
                                                          calls_made().m_memories[block]);
    return copy;
}
