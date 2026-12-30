// La imagen de 640×360 y su copia a la ventana, con lavapipe: primero los píxeles, sobre una
// imagen propia que hace de ventana y que sí se puede leer; después, frames de verdad con el
// swapchain y la validación de sincronización activa.

#include "fake_loader.h"
#include "gpu_test.h"
#include "memory_test.h"

#include "mz/core/arena.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/swapchain.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/placement.h"
#include "mz/renderer/test_pattern.h"
#include "mz/renderer/window_blit.h"
#include "mz/test/diagram_example.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using mz::gpu::frame;
using mz::gpu::frame_loop;
using mz::gpu::present_result;
using mz::gpu::swapchain;
using mz::gpu::validation_warnings;
using mz::renderer::frame_target;
using mz::renderer::test_pattern;

constexpr VkExtent2D exact_window{.width = 1920, .height = 1080};
constexpr VkExtent2D bordered_window{.width = 1366, .height = 768};
constexpr VkExtent2D small_window{.width = 500, .height = 301};

// Un color que el tablero no usa: si se ve, algo quedó sin dibujar.
constexpr VkClearColorValue unseen{{1.0F, 0.0F, 1.0F, 1.0F}};

// Lo que el test le vio grabar al renderer. Es del proceso, como el loader falso: cada test lo
// vacía al empezar.
struct recorded {
    std::uint32_t m_clears = 0;
    std::optional<VkRenderingAttachmentInfo> m_depth;
};

recorded &seen() {
    static recorded calls;
    return calls;
}

VKAPI_ATTR void VKAPI_CALL counted_clear(VkCommandBuffer commands, VkImage image,
                                         VkImageLayout layout, const VkClearColorValue *color,
                                         std::uint32_t count,
                                         const VkImageSubresourceRange *ranges) {
    ++seen().m_clears;
    fake_loader::real<PFN_vkCmdClearColorImage>("vkCmdClearColorImage")(commands, image, layout,
                                                                        color, count, ranges);
}

VKAPI_ATTR void VKAPI_CALL noted_rendering(VkCommandBuffer commands, const VkRenderingInfo *info) {
    if (info->pDepthAttachment != nullptr) {
        seen().m_depth = *info->pDepthAttachment;
    }
    fake_loader::real<PFN_vkCmdBeginRendering>("vkCmdBeginRendering")(commands, info);
}

class RendererTest : public FakeLoaderTest {
protected:
    void SetUp() override {
        FakeLoaderTest::SetUp();
        seen() = {};
        fake_loader::replace("vkCmdClearColorImage", &counted_clear);
        fake_loader::replace("vkCmdBeginRendering", &noted_rendering);
    }
};
class WindowBlitTest : public RendererTest {};
class FrameTargetTest : public RendererTest {};
class TestPatternTest : public RendererTest {};

std::vector<std::uint32_t> compiled(std::string_view shader) {
    const std::vector<std::byte> bytes =
        mz::test::read_file(std::string{MZ_COMPILED_SHADERS} + "/" + std::string{shader} + ".spv");
    if (bytes.empty()) {
        give_up("No se pudo leer el shader compilado.");
    }
    std::vector<std::uint32_t> words(bytes.size() / sizeof(std::uint32_t));
    std::memcpy(words.data(), bytes.data(), bytes.size());
    return words;
}

test_pattern pattern_for(const mz::gpu::device &gpu) {
    return test_pattern::create(gpu, compiled("fullscreen.vert"), compiled("checkerboard.frag"));
}

// Alcanza para la ventana más grande de los tests y su copia en un buffer.
constexpr mz::gpu::allocator_sizes test_sizes{.m_permanent = 24 * 1024 * kib,
                                              .m_pieces = 64 * kib,
                                              .m_staging = 64 * kib,
                                              .m_frame = 16 * kib,
                                              .m_max_permanent = 16,
                                              .m_max_pieces = 16};

// Lo que hace falta para dibujar. Se destruye en orden inverso.
struct renderer_setup {
    memory_setup m_base{mz::gpu::route_request::automatic, test_sizes};
    frame_target m_scene = frame_target::create(m_base.m_gpu, m_base.m_memory);
    test_pattern m_pattern = pattern_for(m_base.m_gpu);
};

void record_frame(const renderer_setup &setup, const frame &current) {
    setup.m_scene.begin(current.m_commands, unseen);
    setup.m_pattern.record(current.m_commands);
    setup.m_scene.end(current.m_commands);
    mz::renderer::record_blit(setup.m_base.m_gpu, current, setup.m_scene);
}

struct pixel {
    int m_red = 0;
    int m_green = 0;
    int m_blue = 0;
};

// Los píxeles de una ventana de `size`, después de un frame. La ventana es una imagen propia, en
// el formato del swapchain: la del swapchain no se puede leer.
struct screenshot {
    VkExtent2D m_size{};
    std::vector<std::byte> m_bytes;

    // En memoria van como azul, verde, rojo y alfa.
    [[nodiscard]] pixel at(std::uint32_t x, std::uint32_t y) const {
        const std::size_t first = ((std::size_t{y} * m_size.width) + x) * 4;
        return {.m_red = std::to_integer<int>(m_bytes[first + 2]),
                .m_green = std::to_integer<int>(m_bytes[first + 1]),
                .m_blue = std::to_integer<int>(m_bytes[first])};
    }
};

void copy_to_buffer(const mz::gpu::device &gpu, VkImage image, VkExtent2D size, VkBuffer target) {
    run_on_gpu(gpu, [&](VkCommandBuffer commands) {
        VkImageMemoryBarrier2 to_readable{};
        to_readable.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        to_readable.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        to_readable.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        to_readable.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        to_readable.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        to_readable.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_readable.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_readable.image = image;
        to_readable.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        to_readable.subresourceRange.levelCount = 1;
        to_readable.subresourceRange.layerCount = 1;
        VkDependencyInfo dependency{};
        dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &to_readable;
        gpu.functions().vkCmdPipelineBarrier2(commands, &dependency);

        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = {.width = size.width, .height = size.height, .depth = 1};
        fake_loader::real<PFN_vkCmdCopyImageToBuffer>("vkCmdCopyImageToBuffer")(
            commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target, 1, &region);
    });
}

screenshot shown_in(renderer_setup &setup, VkExtent2D size) {
    mz::gpu::allocator &memory = setup.m_base.m_memory;
    const mz::gpu::image window =
        memory.create_image({.m_format = VK_FORMAT_B8G8R8A8_SRGB,
                             .m_extent = size,
                             .m_usage = VkImageUsageFlags{VK_IMAGE_USAGE_TRANSFER_DST_BIT} |
                                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT});
    const VkDeviceSize byte_count = VkDeviceSize{size.width} * size.height * 4;
    const mz::gpu::buffer copy = memory.create_buffer(byte_count, 0);

    run_on_gpu(setup.m_base.m_gpu, [&](VkCommandBuffer commands) {
        frame current;
        current.m_commands = commands;
        current.m_image = window.m_handle;
        current.m_extent = size;
        record_frame(setup, current);
    });
    // En otro envío: la última barrera del blit no deja nada con qué encadenar, porque después
    // viene la presentación.
    copy_to_buffer(setup.m_base.m_gpu, window.m_handle, size, copy.m_range.m_handle);

    screenshot taken{.m_size = size, .m_bytes = std::vector<std::byte>(byte_count)};
    std::memcpy(taken.m_bytes.data(), copy.m_range.m_mapped, byte_count);
    memory.destroy(copy);
    memory.destroy(window);
    return taken;
}

// De lineal a los 8 bits de sRGB, con la fórmula de la especificación.
int to_srgb(double linear) {
    const double encoded =
        linear <= 0.0031308 ? linear * 12.92 : (1.055 * std::pow(linear, 1.0 / 2.4)) - 0.055;
    return static_cast<int>(std::lround(encoded * 255.0));
}

// Los colores de checkerboard.frag.
pixel pattern_at(std::uint32_t x, std::uint32_t y) {
    if ((x + y) % 2 == 0) {
        return {.m_red = to_srgb(0.60), .m_green = to_srgb(0.60), .m_blue = to_srgb(0.55)};
    }
    return {.m_red = to_srgb(0.02), .m_green = to_srgb(0.03), .m_blue = to_srgb(0.05)};
}

// La GPU puede redondear la conversión a sRGB un paso para cada lado.
bool alike(const pixel &one, const pixel &other) {
    return std::abs(one.m_red - other.m_red) <= 1 && std::abs(one.m_green - other.m_green) <= 1 &&
           std::abs(one.m_blue - other.m_blue) <= 1;
}

bool is_black(const pixel &color) {
    return color.m_red == 0 && color.m_green == 0 && color.m_blue == 0;
}

// Cuántos píxeles de la ventana no son los que tienen que ser. `expected(x, y)` da el píxel del
// juego que se ve ahí, o vacío en un borde.
template <typename Expected>
std::uint32_t wrong_pixels(const screenshot &taken, Expected expected) {
    std::uint32_t wrong = 0;
    for (std::uint32_t y = 0; y < taken.m_size.height; ++y) {
        for (std::uint32_t x = 0; x < taken.m_size.width; ++x) {
            const std::optional<VkOffset2D> source = expected(x, y);
            const bool is_right =
                source ? alike(taken.at(x, y), pattern_at(static_cast<std::uint32_t>(source->x),
                                                          static_cast<std::uint32_t>(source->y)))
                       : is_black(taken.at(x, y));
            wrong += is_right ? 0 : 1;
        }
    }
    return wrong;
}

VkOffset2D offset(std::uint32_t x, std::uint32_t y) {
    return {.x = static_cast<std::int32_t>(x), .y = static_cast<std::int32_t>(y)};
}

// El criterio del ticket: a 1920×1080, cada píxel del juego es un cuadrado de 3×3.
TEST_F(WindowBlitTest, EveryPixelBecomesASquare) {
    renderer_setup setup;
    const screenshot taken = shown_in(setup, exact_window);
    EXPECT_EQ(
        wrong_pixels(taken, [](std::uint32_t x,
                               std::uint32_t y) { return std::optional{offset(x / 3, y / 3)}; }),
        0U);
}

// Y a 1366×768, de 2×2, con bordes negros.
TEST_F(WindowBlitTest, WhatIsLeftOverIsBlack) {
    renderer_setup setup;
    const screenshot taken = shown_in(setup, bordered_window);
    EXPECT_EQ(wrong_pixels(taken,
                           [](std::uint32_t x, std::uint32_t y) -> std::optional<VkOffset2D> {
                               if (x < 43 || x >= 43 + 1280 || y < 24 || y >= 24 + 720) {
                                   return std::nullopt;
                               }
                               return offset((x - 43) / 2, (y - 24) / 2);
                           }),
              0U);
}

TEST_F(WindowBlitTest, ASmallerWindowShowsTheCenterUnscaled) {
    renderer_setup setup;
    const screenshot taken = shown_in(setup, small_window);
    EXPECT_EQ(
        wrong_pixels(taken, [](std::uint32_t x,
                               std::uint32_t y) { return std::optional{offset(x + 70, y + 29)}; }),
        0U);
}

// Pintar la ventana antes de cubrirla entera sería escribirla dos veces.
TEST_F(WindowBlitTest, OnlyPaintsTheBordersIfThereAreAny) {
    renderer_setup setup;
    static_cast<void>(shown_in(setup, exact_window));
    EXPECT_EQ(seen().m_clears, 0U);
    static_cast<void>(shown_in(setup, bordered_window));
    EXPECT_EQ(seen().m_clears, 1U);
}

// En reverse-Z, 0 es lo más lejano: todo lo que se dibuje después queda más cerca.
TEST_F(FrameTargetTest, DepthStartsAtTheFarthest) {
    renderer_setup setup;
    static_cast<void>(shown_in(setup, small_window));
    const std::optional<VkRenderingAttachmentInfo> depth = seen().m_depth;
    if (!depth) {
        FAIL() << "Se dibujó sin profundidad.";
    }
    EXPECT_EQ(depth->loadOp, VK_ATTACHMENT_LOAD_OP_CLEAR);
    EXPECT_FLOAT_EQ(depth->clearValue.depthStencil.depth, 0.0F);
}

TEST_F(FrameTargetTest, MovingLeavesTheSourceEmpty) {
    memory_setup base{mz::gpu::route_request::automatic, test_sizes};
    frame_target first = frame_target::create(base.m_gpu, base.m_memory);
    const VkImage color = first.color();
    EXPECT_NE(color, VK_NULL_HANDLE);

    const frame_target moved = std::move(first);
    EXPECT_EQ(moved.color(), color);
    // NOLINTNEXTLINE(bugprone-use-after-move): lo que se prueba es el origen vacío.
    EXPECT_EQ(first.color(), VK_NULL_HANDLE);
    // Las dos imágenes siguen vivas, y las suelta solo el movido.
    EXPECT_EQ(base.m_memory.permanent().resource_count(), 2U);
}

TEST_F(FrameTargetTest, ReturnsItsMemory) {
    memory_setup base{mz::gpu::route_request::automatic, test_sizes};
    {
        const frame_target scene = frame_target::create(base.m_gpu, base.m_memory);
        EXPECT_EQ(base.m_memory.permanent().resource_count(), 2U);
    }
    EXPECT_EQ(base.m_memory.permanent().resource_count(), 0U);
}

TEST_F(TestPatternTest, MovingLeavesTheSourceEmpty) {
    renderer_setup setup;
    test_pattern first = pattern_for(setup.m_base.m_gpu);
    const test_pattern moved = std::move(first);
    run_on_gpu(setup.m_base.m_gpu, [&](VkCommandBuffer commands) {
        setup.m_scene.begin(commands, unseen);
        moved.record(commands);
        setup.m_scene.end(commands);
    });
}

// Un frame entero, como en el juego.
present_result draw_one(renderer_setup &setup, frame_loop &frames, swapchain &output) {
    std::optional<frame> current = frames.begin(output);
    if (!current) {
        give_up("No se pudo empezar el frame.");
    }
    record_frame(setup, *current);
    return frames.end(*current, output, mz::renderer::blit_waits_image_at);
}

// Más frames que imágenes y que frames en vuelo: cada uno se reusa varias veces.
constexpr int many_frames = 12;

// El criterio del ticket: cambiar el tamaño de la ventana recalcula el factor, sin un solo
// mensaje de la validación, con la de sincronización activa. Los errores abortarían.
TEST_F(WindowBlitTest, KeepsDrawingWhileTheWindowChanges) {
    const std::uint32_t before = validation_warnings();
    {
        renderer_setup setup;
        swapchain output = swapchain::create(setup.m_base.m_vulkan.m_instance, setup.m_base.m_gpu,
                                             setup.m_base.m_vulkan.m_surface, exact_window);
        frame_loop frames = frame_loop::create(setup.m_base.m_gpu);
        for (const VkExtent2D size : {exact_window, bordered_window, small_window, exact_window}) {
            output.recreate(size);
            for (int i = 0; i < many_frames; ++i) {
                EXPECT_EQ(draw_one(setup, frames, output), present_result::presented);
            }
        }
    }
    EXPECT_EQ(validation_warnings(), before);
    // Solo la ventana con bordes se pinta de negro.
    EXPECT_EQ(seen().m_clears, static_cast<std::uint32_t>(many_frames));
}

// El ejemplo del diagrama del frame mínimo (docs/graphics/diagramas/frame-minimo.d2): seis
// frames, más que los frames en vuelo y que las imágenes, para que se vea cómo se turnan, en una
// ventana con bordes.
TEST_F(WindowBlitTest, WritesTheDiagramExample) {
    renderer_setup setup;
    swapchain output = swapchain::create(setup.m_base.m_vulkan.m_instance, setup.m_base.m_gpu,
                                         setup.m_base.m_vulkan.m_surface, bordered_window);
    frame_loop frames = frame_loop::create(setup.m_base.m_gpu);

    std::string turns;
    int presented = 0;
    constexpr int frame_count = 6;
    for (int i = 0; i < frame_count; ++i) {
        std::optional<frame> current = frames.begin(output);
        if (!current) {
            FAIL() << "No se pudo empezar el frame " << i << ".";
        }
        turns += std::format("{}frame {}: slot {}, imagen {}", i == 0 ? "" : "\\n", i,
                             current->m_slot, current->m_image_index);
        record_frame(setup, *current);
        if (frames.end(*current, output, mz::renderer::blit_waits_image_at) ==
            present_result::presented) {
            ++presented;
        }
    }
    EXPECT_EQ(presented, frame_count);

    const mz::renderer::placement placed =
        mz::renderer::place_image(mz::renderer::internal_size, output.extent());
    const char *format_name =
        output.format().format == VK_FORMAT_B8G8R8A8_SRGB ? "B8G8R8A8_SRGB" : "R8G8B8A8_SRGB";
    const std::string example = std::format(
        "# Generado por WindowBlitTest.WritesTheDiagramExample\n"
        "# (tests/renderer/window_blit_test.cpp), con lavapipe y la ventana offscreen. No se "
        "edita\n"
        "# a mano.\n"
        "example_swapchain: \"{}×{}, {}\\n{} imágenes\" {{class: example}}\n"
        "example_frame: \"{}\" {{class: example}}\n"
        "example_placement: \"factor {}: {}×{}\\ndesde el píxel ({}, {})\" {{class: example}}\n"
        "example_present_result: \"presented en {} de {} frames\" {{class: example}}\n",
        output.extent().width, output.extent().height, format_name, output.image_count(), turns,
        placed.m_factor, placed.m_target.extent.width, placed.m_target.extent.height,
        placed.m_target.offset.x, placed.m_target.offset.y, presented, frame_count);
    mz::test::expect_diagram_example("frame-minimo.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
