// La memoria de un frame de punta a punta, con lavapipe y la ventana offscreen: el anillo, el
// uploader y la cola de liberación, con los frames en vuelo de verdad.
//
// Todavía no hay shaders que lean un uniforme. En su lugar, la GPU copia lo que la CPU escribió en
// el anillo a un buffer que el test lee al final: si un frame pisara lo del anterior, la copia
// traería el valor equivocado.

#include "gpu_test.h"
#include "memory_test.h"

#include "mz/gpu/allocator.h"
#include "mz/gpu/clear.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/frame_ring.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/release_queue.h"
#include "mz/gpu/swapchain.h"
#include "mz/gpu/uploader.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace {

using mz::gpu::buffer;
using mz::gpu::buffer_range;
using mz::gpu::frame;
using mz::gpu::frame_loop;
using mz::gpu::frame_ring;
using mz::gpu::piece;
using mz::gpu::release_queue;
using mz::gpu::route_request;
using mz::gpu::swapchain;
using mz::gpu::upload_route;
using mz::gpu::uploader;
using mz::gpu::validation_warnings;

class FrameMemoryTest : public MemoryTest {};

constexpr std::uint32_t frame_count = 12;
constexpr VkClearColorValue background{{0.02F, 0.03F, 0.05F, 1.0F}};

// Como en el juego: frames se destruye primero, y al hacerlo espera a la GPU.
struct frame_setup : memory_setup {
    explicit frame_setup(route_request request = route_request::automatic)
        : memory_setup(request) {}

    swapchain m_output = swapchain::create(m_vulkan.m_instance, m_gpu, m_vulkan.m_surface,
                                           {.width = 640, .height = 360});
    frame_ring m_ring{m_memory.frame_memory(), m_memory.frame_alignment()};
    frame_loop m_frames = frame_loop::create(m_gpu);
};

// Un frame entero: `collect` libera lo que la GPU terminó, y `write` graba al comienzo.
template <std::invocable Collect, std::invocable<const frame &> Write>
void draw(frame_setup &setup, Collect collect, Write write) {
    const std::optional<frame> current = setup.m_frames.begin(setup.m_output);
    if (!current) {
        give_up("No se pudo empezar el frame.");
    }
    collect();
    setup.m_ring.begin_frame(current->m_slot);
    write(*current);
    setup.m_ring.end_frame();
    mz::gpu::record_clear(setup.m_gpu, *current, background);
    static_cast<void>(setup.m_frames.end(*current, setup.m_output, mz::gpu::clear_waits_image_at));
}

// Un frame sin nada que liberar.
template <std::invocable<const frame &> Write> void draw(frame_setup &setup, Write write) {
    draw(setup, [] {}, write);
}

// Lo que copió la GPU queda visible para la CPU cuando la fence avise.
void show_copies_to_the_cpu(const frame_setup &setup, VkCommandBuffer commands) {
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
    setup.m_gpu.functions().vkCmdPipelineBarrier2(commands, &dependency);
}

// El criterio del ticket: un uniforme que cambia cada frame, sin un solo aviso de la validación,
// y la GPU lee en cada frame el valor de ese frame.
TEST_F(FrameMemoryTest, EachFrameReadsItsOwnValue) {
    const std::uint32_t before = validation_warnings();
    {
        frame_setup setup;
        const buffer seen = setup.m_memory.create_buffer(frame_count * sizeof(std::uint32_t),
                                                         VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        for (std::uint32_t number = 0; number < frame_count; ++number) {
            draw(setup, [&](const frame &current) {
                const std::uint32_t value = 1000 + number;
                const buffer_range uniform = setup.m_ring.allocate(sizeof(value));
                std::memcpy(uniform.m_mapped, &value, sizeof(value));
                const VkBufferCopy region{.srcOffset = uniform.m_offset,
                                          .dstOffset = number * sizeof(value),
                                          .size = sizeof(value)};
                setup.m_gpu.functions().vkCmdCopyBuffer(current.m_commands, uniform.m_handle,
                                                        seen.m_range.m_handle, 1, &region);
                show_copies_to_the_cpu(setup, current.m_commands);
            });
        }
        setup.m_frames.finish();

        std::array<std::uint32_t, frame_count> values{};
        std::memcpy(values.data(), seen.m_range.m_mapped, sizeof(values));
        for (std::uint32_t number = 0; number < frame_count; ++number) {
            EXPECT_EQ(values.at(number), 1000 + number) << "frame " << number;
        }
        setup.m_memory.destroy(seen);
    }
    EXPECT_EQ(validation_warnings(), before);
}

// Lo que va a hacer el corte: cada frame suelta el pedazo del anterior y sube uno nuevo, con el
// anillo como origen de las copias. El código es el mismo por las dos rutas.
TEST_F(FrameMemoryTest, PiecesAreReplacedEveryFrame) {
    const std::uint32_t before = validation_warnings();
    for (const route_request request : both_routes) {
        SCOPED_TRACE(request == route_request::automatic ? "directa" : "staging");
        calls_made() = {};
        frame_setup setup{request};
        uploader uploads{setup.m_gpu, setup.m_bookkeeping, setup.m_memory.staging(), 4};
        release_queue<piece> old_pieces{setup.m_bookkeeping, 8, "pedazos por liberar"};
        const auto free_piece = [&](const piece &old) { setup.m_memory.free_piece(old); };
        constexpr std::size_t piece_size = 96;
        const auto pattern = [](std::uint32_t number) {
            return std::vector<std::byte>(piece_size, static_cast<std::byte>(number + 1));
        };

        std::optional<piece> alive;
        for (std::uint32_t number = 0; number < frame_count; ++number) {
            const auto collect = [&] {
                old_pieces.collect(setup.m_frames.completed(), free_piece);
            };
            draw(setup, collect, [&](const frame &current) {
                uploads.recycle(setup.m_ring.allocate(1024));
                if (alive) {
                    old_pieces.retire(*alive, setup.m_frames.started());
                }
                alive = setup.m_memory.allocate_piece(piece_size, 32);
                uploads.upload(alive->m_range, 0, pattern(number));
                uploads.record(current.m_commands);
            });
            // El de este frame, más los que la GPU todavía puede estar leyendo.
            EXPECT_LE(setup.m_memory.pieces().resource_count(), 1 + mz::gpu::frames_in_flight);
        }
        EXPECT_EQ(setup.m_memory.pieces().resource_count(), 1 + mz::gpu::frames_in_flight);

        // Al cerrar: esperar a la GPU, y la cola se vacía.
        setup.m_frames.finish();
        old_pieces.collect(setup.m_frames.completed(), free_piece);
        EXPECT_TRUE(old_pieces.empty());
        if (!alive) {
            FAIL() << "No quedó ningún pedazo.";
        }
        const bool is_direct = alive->m_range.m_mapped != nullptr;
        const std::vector<std::byte> last =
            is_direct ? std::vector<std::byte>(alive->m_range.m_mapped,
                                               alive->m_range.m_mapped + piece_size)
                      : read_block(setup.m_gpu, 1, alive->m_range.m_offset, piece_size);
        EXPECT_EQ(last, pattern(frame_count - 1));
        EXPECT_EQ(calls_made().m_copies, is_direct ? 0U : frame_count);
        setup.m_memory.free_piece(*alive);
    }
    EXPECT_EQ(validation_warnings(), before);
}

// Una línea más de un texto del diagrama, donde \n es un salto.
void add_line(std::string &text, const std::string &line) {
    text += text.empty() ? line : "\\n" + line;
}

// El ejemplo del diagrama (docs/graphics/diagramas/subida.d2): una malla y dos pedazos por las dos
// rutas, y después cinco frames que sueltan un pedazo cada uno. Las llamadas van en el orden en que
// las numera el diagrama.
TEST_F(FrameMemoryTest, WritesTheDiagramExample) {
    std::string plans;
    std::string ranges;
    std::string copies;
    std::string slots;
    std::string releases;
    for (const route_request request : both_routes) {
        calls_made() = {};
        frame_setup setup{request};
        uploader uploads{setup.m_gpu, setup.m_bookkeeping, setup.m_memory.staging(), 4};
        const bool is_direct = setup.m_memory.route() == upload_route::direct;
        const char *const route = is_direct ? "directa" : "staging";
        buffer mesh;
        piece first;
        piece second;
        draw(setup, [&](const frame &current) {
            const buffer_range source = setup.m_ring.allocate(1024);
            mesh = setup.m_memory.create_buffer(256, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            first = setup.m_memory.allocate_piece(100, 32);
            second = setup.m_memory.allocate_piece(96, 32);
            uploads.recycle(source);
            uploads.upload(mesh.m_range, 0, std::vector<std::byte>(256));
            uploads.upload(second.m_range, 0, std::vector<std::byte>(96));
            const VkDeviceSize staged = uploads.used();
            uploads.record(current.m_commands);
            add_line(copies, std::format("{}: {} bytes en el origen, {} copias", route, staged,
                                         calls_made().m_copies));
        });
        setup.m_frames.finish();
        // Contadas al final: crear la malla y los pedazos no pidió ninguna más.
        add_line(plans,
                 std::format("{}: {} vkAllocateMemory", route, calls_made().m_memories.size()));

        // El reparto y los frames no dependen de la ruta: se muestran una vez.
        if (is_direct) {
            ranges = std::format("malla: 256 bytes desde 0, en su VkBuffer\\npedazo 1: 100 bytes "
                                 "desde {}\\npedazo 2: 96 bytes desde {}",
                                 first.m_range.m_offset, second.m_range.m_offset);
        }
        setup.m_memory.free_piece(first);
        setup.m_memory.free_piece(second);
        setup.m_memory.destroy(mesh);
    }

    frame_setup setup;
    release_queue<piece> old_pieces{setup.m_bookkeeping, 8, "pedazos por liberar"};
    const auto free_piece = [&](const piece &old) { setup.m_memory.free_piece(old); };
    constexpr int shown_frames = 5;
    for (int i = 0; i < shown_frames; ++i) {
        std::size_t released = 0;
        const auto collect = [&] {
            const std::size_t waiting = old_pieces.size();
            old_pieces.collect(setup.m_frames.completed(), free_piece);
            released = waiting - old_pieces.size();
        };
        draw(setup, collect, [&](const frame &current) {
            const std::uint64_t number = setup.m_frames.started();
            add_line(slots, std::format("frame {}: slot {}, desde el byte {}", number,
                                        current.m_slot, setup.m_ring.allocate(64).m_offset));
            old_pieces.retire(setup.m_memory.allocate_piece(96, 32), number);
            add_line(releases,
                     std::format("frame {}: la GPU terminó hasta el {}, libera {}, suelta 1",
                                 number, setup.m_frames.completed(), released));
        });
    }
    setup.m_frames.finish();
    old_pieces.collect(setup.m_frames.completed(), free_piece);

    const std::string example =
        std::format("# Generado por FrameMemoryTest.WritesTheDiagramExample "
                    "(tests/gpu/frame_memory_test.cpp),\n"
                    "# con lavapipe y la ventana offscreen. No se edita a mano.\n"
                    "example_memory_plan: \"{}\" {{class: example}}\n"
                    "example_buffer_range: \"{}\" {{class: example}}\n"
                    "example_pending_copy: \"{}\" {{class: example}}\n"
                    "example_frame_memory: \"slots de 16 KiB\\n{}\" {{class: example}}\n"
                    "example_release_queue: \"{}\" {{class: example}}\n",
                    plans, ranges, copies, slots, releases);
    mz::test::expect_diagram_example("subida.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

} // namespace
