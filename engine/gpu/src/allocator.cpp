#include "mz/gpu/allocator.h"

#include "load.h"

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/offset_allocator.h"
#include "mz/gpu/block_space.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/functions.h"
#include "mz/gpu/init_error.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/requirements.h"

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <utility>

namespace mz::gpu {
namespace {

VkPhysicalDeviceLimits limits_of(const instance &owner, const device &gpu) {
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization): la llamada la llena entera.
    VkPhysicalDeviceProperties properties{};
    owner.functions().vkGetPhysicalDeviceProperties(gpu.physical(), &properties);
    return properties.limits;
}

// Una sola para todo lo del frame: la GPU pide una para los uniformes y otra para los arreglos, y
// las dos son potencias de 2, así que la mayor sirve para ambas. Al menos 16, lo que mide un vec4:
// una GPU puede no pedir nada, y la CPU igual escribe floats e índices ahí.
VkDeviceSize frame_alignment_of(const VkPhysicalDeviceLimits &limits) {
    return std::max({limits.minUniformBufferOffsetAlignment, limits.minStorageBufferOffsetAlignment,
                     VkDeviceSize{16}});
}

VkBufferCreateInfo describe_buffer(VkDeviceSize size, VkBufferUsageFlags usage) {
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    info.usage = usage;
    // Una sola cola: ningún recurso se comparte.
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    return info;
}

VkImageCreateInfo describe_image(const image_info &wanted) {
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization): samples se llena abajo.
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = wanted.m_format;
    info.extent = {.width = wanted.m_extent.width, .height = wanted.m_extent.height, .depth = 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    // El orden de bytes que prefiere la GPU, que la CPU no conoce.
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = wanted.m_usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    return info;
}

// Lo que pediría un recurso, sin crearlo.
VkMemoryRequirements needs_of(const device &gpu, const VkBufferCreateInfo &info) {
    VkDeviceBufferMemoryRequirements question{};
    question.sType = VK_STRUCTURE_TYPE_DEVICE_BUFFER_MEMORY_REQUIREMENTS;
    question.pCreateInfo = &info;
    VkMemoryRequirements2 answer{};
    answer.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
    gpu.functions().vkGetDeviceBufferMemoryRequirements(gpu.handle(), &question, &answer);
    return answer.memoryRequirements;
}

VkMemoryRequirements needs_of(const device &gpu, const VkImageCreateInfo &info) {
    VkDeviceImageMemoryRequirements question{};
    question.sType = VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS;
    question.pCreateInfo = &info;
    VkMemoryRequirements2 answer{};
    answer.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
    gpu.functions().vkGetDeviceImageMemoryRequirements(gpu.handle(), &question, &answer);
    return answer.memoryRequirements;
}

} // namespace

allocator::allocator(const instance &owner, const device &gpu, core::arena &bookkeeping,
                     const allocator_sizes &sizes)
    : m_device(gpu.handle()), m_functions(gpu.functions()),
      m_frame_alignment(frame_alignment_of(limits_of(owner, gpu))),
      m_permanent(bookkeeping,
                  {.m_name = "permanente",
                   .m_size = sizes.m_permanent,
                   .m_max_resources = sizes.m_max_permanent},
                  limits_of(owner, gpu).bufferImageGranularity),
      m_pieces(
          bookkeeping,
          {.m_name = "pedazos", .m_size = sizes.m_pieces, .m_max_resources = sizes.m_max_pieces},
          limits_of(owner, gpu).bufferImageGranularity) {}

std::optional<init_error> allocator::build(const instance &owner, const device &gpu,
                                           const allocator_sizes &sizes, route_request request) {
    // Qué tipos de memoria admite todo lo que va a vivir en los bloques. Un ejemplo de cada clase
    // alcanza: la especificación garantiza los mismos tipos para todo buffer con estos usos (o
    // menos), para toda imagen de color y para toda la de este formato de profundidad. El tamaño
    // no importa.
    const VkMemoryRequirements permanent =
        needs_of(gpu, describe_buffer(sizes.m_permanent, block_buffer_usage));
    const VkMemoryRequirements pieces =
        needs_of(gpu, describe_buffer(sizes.m_pieces, block_buffer_usage));
    const VkDeviceSize frame_size = VkDeviceSize{sizes.m_frame} * frames_in_flight;
    const VkMemoryRequirements frames =
        needs_of(gpu, describe_buffer(frame_size, frame_buffer_usage));
    const VkMemoryRequirements staging =
        needs_of(gpu, describe_buffer(sizes.m_staging, VK_BUFFER_USAGE_TRANSFER_SRC_BIT));
    constexpr VkExtent2D any_extent{.width = 64, .height = 64};
    const VkMemoryRequirements color =
        needs_of(gpu, describe_image({.m_format = VK_FORMAT_R8G8B8A8_SRGB,
                                      .m_extent = any_extent,
                                      .m_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}));
    const VkMemoryRequirements depth =
        needs_of(gpu, describe_image({.m_format = depth_format,
                                      .m_extent = any_extent,
                                      .m_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT}));

    VkPhysicalDeviceMemoryProperties memory{};
    owner.functions().vkGetPhysicalDeviceMemoryProperties(gpu.physical(), &memory);
    const std::optional<memory_plan> plan = plan_memory(
        memory,
        {.m_block_types = permanent.memoryTypeBits & color.memoryTypeBits & depth.memoryTypeBits,
         .m_upload_types = frames.memoryTypeBits & staging.memoryTypeBits},
        request);
    if (!plan) {
        init_error error{.m_failure = init_failure::no_suitable_gpu,
                         .m_name = shared_memory_requirement};
        std::ranges::copy(gpu.name(), error.m_gpu.begin());
        return error;
    }
    m_plan = *plan;

    // Cada bloque mide lo que pide un buffer que lo cubre entero, que puede ser algo más que su
    // tamaño.
    const bool is_direct = m_plan.m_route == upload_route::direct;
    if (const auto failed =
            reserve(m_permanent_block, permanent.size, m_plan.m_block_type, is_direct)) {
        return failed;
    }
    if (const auto failed = reserve(m_pieces_block, pieces.size, m_plan.m_block_type, is_direct)) {
        return failed;
    }
    m_pieces_buffer = whole_buffer(m_pieces_block, sizes.m_pieces, block_buffer_usage);
    if (const auto failed = reserve(m_frame_block, frames.size, m_plan.m_upload_type, true)) {
        return failed;
    }
    m_frame = mapped_range(m_frame_block, frame_size, frame_buffer_usage);

    if (is_direct) {
        return std::nullopt;
    }
    if (const auto failed = reserve(m_staging_block, staging.size, m_plan.m_upload_type, true)) {
        return failed;
    }
    m_staging = mapped_range(m_staging_block, sizes.m_staging, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    touch_on_gpu(gpu, sizes);
    return std::nullopt;
}

std::optional<init_error> allocator::reserve(block &reserved, VkDeviceSize size, std::uint32_t type,
                                             bool is_mapped) {
    VkMemoryAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    info.allocationSize = size;
    info.memoryTypeIndex = type;
    if (const VkResult result =
            m_functions.vkAllocateMemory(m_device, &info, nullptr, &reserved.m_memory);
        result != VK_SUCCESS) {
        reserved.m_memory = VK_NULL_HANDLE;
        return init_error{.m_failure = init_failure::call_failed,
                          .m_name = "vkAllocateMemory",
                          .m_result = result};
    }
    if (is_mapped) {
        // Mapeado siempre: mapear es una llamada al driver, y no hace falta soltarlo para que la
        // GPU use la memoria.
        void *mapped = nullptr;
        detail::check_call(
            m_functions.vkMapMemory(m_device, reserved.m_memory, 0, VK_WHOLE_SIZE, 0, &mapped),
            "vkMapMemory");
        reserved.m_mapped = static_cast<std::byte *>(mapped);
        // En una integrada, el sistema operativo entrega cada página recién cuando se usa. Se
        // tocan todas aquí, y no en medio de un frame.
        std::memset(reserved.m_mapped, 0, size);
    }
    return std::nullopt;
}

VkBuffer allocator::whole_buffer(const block &target, VkDeviceSize size,
                                 VkBufferUsageFlags usage) const {
    const VkBufferCreateInfo info = describe_buffer(size, usage);
    VkBuffer made = VK_NULL_HANDLE;
    detail::check_call(m_functions.vkCreateBuffer(m_device, &info, nullptr, &made),
                       "vkCreateBuffer");
    detail::check_call(m_functions.vkBindBufferMemory(m_device, made, target.m_memory, 0),
                       "vkBindBufferMemory");
    return made;
}

buffer_range allocator::mapped_range(const block &target, VkDeviceSize size,
                                     VkBufferUsageFlags usage) const {
    return {.m_handle = whole_buffer(target, size, usage),
            .m_offset = 0,
            .m_size = size,
            .m_mapped = target.m_mapped};
}

void allocator::touch_on_gpu(const device &gpu, const allocator_sizes &sizes) const {
    // El permanente todavía no tiene recursos: un buffer que lo cubre, solo para llenarlo.
    const VkBuffer whole_permanent =
        whole_buffer(m_permanent_block, sizes.m_permanent, block_buffer_usage);

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = gpu.queue_family();
    VkCommandPool pool = VK_NULL_HANDLE;
    detail::check_call(m_functions.vkCreateCommandPool(m_device, &pool_info, nullptr, &pool),
                       "vkCreateCommandPool");
    VkCommandBufferAllocateInfo commands_info{};
    commands_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commands_info.commandPool = pool;
    commands_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands_info.commandBufferCount = 1;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    detail::check_call(m_functions.vkAllocateCommandBuffers(m_device, &commands_info, &commands),
                       "vkAllocateCommandBuffers");

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    detail::check_call(m_functions.vkBeginCommandBuffer(commands, &begin), "vkBeginCommandBuffer");
    m_functions.vkCmdFillBuffer(commands, whole_permanent, 0, VK_WHOLE_SIZE, 0);
    m_functions.vkCmdFillBuffer(commands, m_pieces_buffer, 0, VK_WHOLE_SIZE, 0);
    detail::check_call(m_functions.vkEndCommandBuffer(commands), "vkEndCommandBuffer");

    VkCommandBufferSubmitInfo submitted{};
    submitted.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    submitted.commandBuffer = commands;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &submitted;
    detail::check_call(m_functions.vkQueueSubmit2(gpu.queue(), 1, &submit, VK_NULL_HANDLE),
                       "vkQueueSubmit2");
    // Al iniciar no hay nada más en la GPU: esperarla entera es lo más simple.
    detail::check_call(m_functions.vkDeviceWaitIdle(m_device), "vkDeviceWaitIdle");

    m_functions.vkDestroyCommandPool(m_device, pool, nullptr);
    m_functions.vkDestroyBuffer(m_device, whole_permanent, nullptr);
}

allocator::allocator(allocator &&other) noexcept
    : m_device(std::exchange(other.m_device, VK_NULL_HANDLE)), m_functions(other.m_functions),
      m_plan(other.m_plan), m_permanent_block(std::exchange(other.m_permanent_block, {})),
      m_pieces_block(std::exchange(other.m_pieces_block, {})),
      m_frame_block(std::exchange(other.m_frame_block, {})),
      m_staging_block(std::exchange(other.m_staging_block, {})),
      m_pieces_buffer(std::exchange(other.m_pieces_buffer, VK_NULL_HANDLE)),
      m_frame(std::exchange(other.m_frame, {})), m_frame_alignment(other.m_frame_alignment),
      m_staging(std::exchange(other.m_staging, {})), m_permanent(std::move(other.m_permanent)),
      m_pieces(std::move(other.m_pieces)) {}

allocator::~allocator() {
    if (m_device == VK_NULL_HANDLE) {
        return;
    }
    MZ_ASSERT(m_permanent.resource_count() == 0 && m_pieces.resource_count() == 0,
              "memoria de la GPU sin soltar: {} recursos permanentes y {} pedazos",
              m_permanent.resource_count(), m_pieces.resource_count());
    // Destruir un handle nulo no hace nada: sirve también si la creación quedó a medias. Liberar
    // la memoria la desmapea.
    m_functions.vkDestroyBuffer(m_device, m_staging.m_handle, nullptr);
    m_functions.vkDestroyBuffer(m_device, m_frame.m_handle, nullptr);
    m_functions.vkDestroyBuffer(m_device, m_pieces_buffer, nullptr);
    m_functions.vkFreeMemory(m_device, m_staging_block.m_memory, nullptr);
    m_functions.vkFreeMemory(m_device, m_frame_block.m_memory, nullptr);
    m_functions.vkFreeMemory(m_device, m_pieces_block.m_memory, nullptr);
    m_functions.vkFreeMemory(m_device, m_permanent_block.m_memory, nullptr);
}

buffer allocator::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage) {
    MZ_ASSERT((usage & ~block_buffer_usage) == 0,
              "create_buffer con un uso fuera de block_buffer_usage: {:#x}",
              usage & ~block_buffer_usage);
    const VkBufferCreateInfo info = describe_buffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    VkBuffer made = VK_NULL_HANDLE;
    detail::check_call(m_functions.vkCreateBuffer(m_device, &info, nullptr, &made),
                       "vkCreateBuffer");
    VkMemoryRequirements needs{};
    m_functions.vkGetBufferMemoryRequirements(m_device, made, &needs);
    const core::allocation place = m_permanent.place(needs, resource_kind::buffer);
    detail::check_call(
        m_functions.vkBindBufferMemory(m_device, made, m_permanent_block.m_memory, place.m_offset),
        "vkBindBufferMemory");
    std::byte *const mapped = m_permanent_block.m_mapped;
    return {.m_range = {.m_handle = made,
                        .m_offset = 0,
                        .m_size = size,
                        .m_mapped = mapped == nullptr ? nullptr : mapped + place.m_offset},
            .m_place = place};
}

image allocator::create_image(const image_info &info) {
    const VkImageCreateInfo described = describe_image(info);
    VkImage made = VK_NULL_HANDLE;
    detail::check_call(m_functions.vkCreateImage(m_device, &described, nullptr, &made),
                       "vkCreateImage");
    VkMemoryRequirements needs{};
    m_functions.vkGetImageMemoryRequirements(m_device, made, &needs);
    MZ_CHECK((needs.memoryTypeBits & (std::uint32_t{1} << m_plan.m_block_type)) != 0,
             "una imagen de formato {} no se puede guardar en el bloque permanente: la "
             "profundidad tiene que ser depth_format",
             static_cast<int>(info.m_format));
    const core::allocation place = m_permanent.place(needs, resource_kind::image);
    detail::check_call(
        m_functions.vkBindImageMemory(m_device, made, m_permanent_block.m_memory, place.m_offset),
        "vkBindImageMemory");
    return {.m_handle = made, .m_place = place};
}

// El lugar se devuelve primero: devolverlo dos veces aborta antes de darle a Vulkan un handle que
// ya no existe.
void allocator::destroy(const buffer &old) {
    m_permanent.free(old.m_place);
    m_functions.vkDestroyBuffer(m_device, old.m_range.m_handle, nullptr);
}

void allocator::destroy(const image &old) {
    m_permanent.free(old.m_place);
    m_functions.vkDestroyImage(m_device, old.m_handle, nullptr);
}

piece allocator::allocate_piece(VkDeviceSize size, VkDeviceSize alignment) {
    const core::allocation place = m_pieces.place(
        {.size = size, .alignment = alignment, .memoryTypeBits = 0}, resource_kind::buffer);
    std::byte *const mapped = m_pieces_block.m_mapped;
    return {.m_range = {.m_handle = m_pieces_buffer,
                        .m_offset = place.m_offset,
                        .m_size = size,
                        .m_mapped = mapped == nullptr ? nullptr : mapped + place.m_offset},
            .m_place = place};
}

} // namespace mz::gpu
