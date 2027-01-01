// El ejemplo del diagrama del frame mínimo (docs/graphics/diagramas/frame-minimo.d2), con los
// mismos pasos que el juego. No se compila para Windows: los números del ejemplo (cuántas imágenes
// hay y en qué orden llegan) son los de la ventana offscreen, que ahí no existe.

#include "fake_loader.h"
#include "gpu_test.h"
#include "memory_test.h"
#include "renderer_test.h"

#include "mz/gpu/allocator.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/frame_ring.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/swapchain.h"
#include "mz/gpu/uploader.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/renderer/placement.h"
#include "mz/renderer/static_mesh.h"
#include "mz/renderer/window_blit.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <array>
#include <format>
#include <optional>
#include <string>

namespace {

using mz::gpu::frame;
using mz::gpu::frame_loop;
using mz::gpu::frame_ring;
using mz::gpu::swapchain;
using mz::gpu::uploader;
using mz::renderer::frame_target;
using mz::renderer::mesh_instance;
using mz::renderer::mesh_pass;
using mz::renderer::static_mesh;

class FrameDiagramTest : public FakeLoaderTest {};

constexpr VkExtent2D bordered_window{.width = 1366, .height = 768};
constexpr VkClearColorValue background{{0.02F, 0.03F, 0.05F, 1.0F}};
constexpr mz::gpu::allocator_sizes sizes{.m_permanent = 4 * 1024 * kib,
                                         .m_pieces = 64 * kib,
                                         .m_staging = 64 * kib,
                                         .m_frame = 64 * kib,
                                         .m_max_permanent = 16,
                                         .m_max_pieces = 16};

// Seis frames, más que los frames en vuelo y que las imágenes, para que se vea cómo se turnan, en
// una ventana con bordes.
TEST_F(FrameDiagramTest, WritesTheDiagramExample) {
    memory_setup base{mz::gpu::route_request::automatic, sizes};
    const mz::gpu::device &gpu = base.m_gpu;
    frame_ring ring{base.m_memory.frame_memory(), base.m_memory.frame_alignment()};
    uploader uploads{gpu, base.m_bookkeeping, base.m_memory.staging(), 8};
    const frame_target scene = frame_target::create(gpu, base.m_memory);
    const mesh_pass meshes = mesh_pass_for(gpu, base.m_memory);
    const test_mesh source = cube();
    const static_mesh box = mz::renderer::upload_mesh(base.m_memory, uploads, source.view());
    const std::array objects{mesh_instance{.m_mesh = &box, .m_transform = {}}};
    swapchain output =
        swapchain::create(base.m_vulkan.m_instance, gpu, base.m_vulkan.m_surface, bordered_window);
    frame_loop frames = frame_loop::create(gpu);

    std::string turns;
    int presented = 0;
    constexpr int frame_count = 6;
    for (int i = 0; i < frame_count; ++i) {
        const std::optional<frame> current = frames.begin(output);
        if (!current) {
            FAIL() << "No se pudo empezar el frame " << i << ".";
        }
        turns += std::format("{}frame {}: slot {}, imagen {}", i == 0 ? "" : "\\n", i,
                             current->m_slot, current->m_image_index);
        ring.begin_frame(current->m_slot);
        uploads.record(current->m_commands);
        scene.begin(current->m_commands, background);
        meshes.record(current->m_commands, ring, camera_at({0.0F, 0.0F, 3.0F}, {0.0F, 0.0F, 0.0F}),
                      objects);
        scene.end(current->m_commands);
        mz::renderer::record_blit(gpu, *current, scene);
        ring.end_frame();
        if (frames.end(*current, output, mz::renderer::blit_waits_image_at) ==
            mz::gpu::present_result::presented) {
            ++presented;
        }
    }
    EXPECT_EQ(presented, frame_count);

    const mz::renderer::placement placed =
        mz::renderer::place_image(mz::renderer::internal_size, output.extent());
    const char *format_name =
        output.format().format == VK_FORMAT_B8G8R8A8_SRGB ? "B8G8R8A8_SRGB" : "R8G8B8A8_SRGB";
    const std::string example = std::format(
        "# Generado por FrameDiagramTest.WritesTheDiagramExample\n"
        "# (tests/renderer/frame_diagram_linux_test.cpp), con lavapipe y la ventana offscreen. No "
        "se\n"
        "# edita a mano.\n"
        "example_swapchain: \"{}×{}, {}\\n{} imágenes\" {{class: example}}\n"
        "example_frame: \"{}\" {{class: example}}\n"
        "example_static_mesh: \"un cubo: {} vértices\\ny {} índices\" {{class: example}}\n"
        "example_mesh_instance: \"{} objeto, y lugar para {}:\\n{} bytes del slot con la cámara\" "
        "{{class: example}}\n"
        "example_placement: \"factor {}: {}×{}\\ndesde el píxel ({}, {})\" {{class: example}}\n"
        "example_present_result: \"presented en {} de {} frames\" {{class: example}}\n",
        output.extent().width, output.extent().height, format_name, output.image_count(), turns,
        source.m_vertices.size(), box.m_index_count, objects.size(), mesh_pass::max_objects,
        ring.peak(), placed.m_factor, placed.m_target.extent.width, placed.m_target.extent.height,
        placed.m_target.offset.x, placed.m_target.offset.y, presented, frame_count);
    mz::test::expect_diagram_example("frame-minimo.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
    frames.finish();
    mz::renderer::destroy_mesh(base.m_memory, box);
}

} // namespace
