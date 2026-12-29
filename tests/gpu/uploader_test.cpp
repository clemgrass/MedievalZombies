// Las subidas a la GPU sobre lavapipe: los mismos datos llegan por las dos rutas.

#include "fake_loader.h"
#include "memory_test.h"

#include "mz/gpu/allocator.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/uploader.h"
#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace {

using mz::gpu::buffer;
using mz::gpu::buffer_range;
using mz::gpu::piece;
using mz::gpu::route_request;
using mz::gpu::upload_route;
using mz::gpu::uploader;
using mz::gpu::validation_warnings;

class UploaderTest : public MemoryTest {};
class UploaderDeathTest : public MemoryTest {};

// La posición de cada bloque en vulkan_calls::m_memories.
constexpr std::size_t permanent_block = 0;
constexpr std::size_t pieces_block = 1;

struct upload_setup : memory_setup {
    explicit upload_setup(route_request request = route_request::automatic)
        : memory_setup(request), m_uploads(m_gpu, m_bookkeeping, m_memory.staging(), 8) {}

    uploader m_uploads;
};

std::vector<std::byte> pattern(std::size_t size, std::uint8_t first) {
    std::vector<std::byte> bytes(size);
    for (std::size_t i = 0; i < size; ++i) {
        bytes[i] = static_cast<std::byte>(first + i);
    }
    return bytes;
}

// Graba lo subido, lo envía, espera y suelta el staging: el ciclo entero.
void finish(upload_setup &setup) {
    run_on_gpu(setup.m_gpu, [&](VkCommandBuffer commands) { setup.m_uploads.record(commands); });
    setup.m_uploads.recycle();
}

// Lo que quedó en un tramo, visto desde su bloque. En la ruta directa el bloque ya está mapeado.
std::vector<std::byte> read(const upload_setup &setup, const buffer_range &range, std::size_t block,
                            VkDeviceSize block_offset, std::size_t size) {
    if (range.m_mapped != nullptr) {
        const std::span<const std::byte> bytes{range.m_mapped, size};
        return {bytes.begin(), bytes.end()};
    }
    return read_block(setup.m_gpu, block, block_offset, size);
}

// El criterio del ticket: las dos rutas dejan lo mismo, y quien sube no sabe por cuál fue.
TEST_F(UploaderTest, TheDataArrivesByBothRoutes) {
    const std::uint32_t before = validation_warnings();
    for (const route_request request : both_routes) {
        SCOPED_TRACE(request == route_request::automatic ? "directa" : "staging");
        calls_made() = {};
        upload_setup setup{request};
        // Uno antes, para que el lugar no sea el comienzo del bloque.
        const buffer other = setup.m_memory.create_buffer(64, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        const buffer mesh = setup.m_memory.create_buffer(256, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        const piece first = setup.m_memory.allocate_piece(96, 32);
        const piece second = setup.m_memory.allocate_piece(96, 32);

        const std::vector<std::byte> vertices = pattern(256, 1);
        const std::vector<std::byte> cut = pattern(96, 100);
        setup.m_uploads.upload(mesh.m_range, 0, vertices);
        setup.m_uploads.upload(second.m_range, 0, cut);
        finish(setup);

        EXPECT_EQ(read(setup, mesh.m_range, permanent_block, mesh.m_place.m_offset, 256), vertices);
        EXPECT_EQ(read(setup, second.m_range, pieces_block, second.m_place.m_offset, 96), cut);
        // Al lado no se escribió nada: siguen los ceros con que se tocó el bloque.
        EXPECT_EQ(read(setup, first.m_range, pieces_block, first.m_place.m_offset, 96),
                  std::vector<std::byte>(96));

        setup.m_memory.free_piece(first);
        setup.m_memory.free_piece(second);
        setup.m_memory.destroy(mesh);
        setup.m_memory.destroy(other);
    }
    EXPECT_EQ(validation_warnings(), before);
}

// Vértices e índices en un mismo tramo, en dos subidas: cada una en su parte.
TEST_F(UploaderTest, WritesFromAnOffset) {
    for (const route_request request : both_routes) {
        SCOPED_TRACE(request == route_request::automatic ? "directa" : "staging");
        calls_made() = {};
        upload_setup setup{request};
        const piece cut = setup.m_memory.allocate_piece(128, 32);
        setup.m_uploads.upload(cut.m_range, 0, pattern(100, 1));
        setup.m_uploads.upload(cut.m_range, 100, pattern(28, 101));
        finish(setup);

        EXPECT_EQ(read(setup, cut.m_range, pieces_block, cut.m_place.m_offset, 128),
                  pattern(128, 1));
        setup.m_memory.free_piece(cut);
    }
}

TEST_F(UploaderTest, TheDirectRouteCopiesNothing) {
    upload_setup setup;
    const piece cut = setup.m_memory.allocate_piece(96, 32);
    setup.m_uploads.upload(cut.m_range, 0, pattern(96, 1));
    finish(setup);

    EXPECT_EQ(calls_made().m_copies, 0U);
    EXPECT_EQ(setup.m_uploads.peak(), 0U);
    setup.m_memory.free_piece(cut);
}

TEST_F(UploaderTest, RecyclingEmptiesTheStagingAndKeepsThePeak) {
    upload_setup setup{route_request::force_staging};
    const piece cut = setup.m_memory.allocate_piece(96, 32);
    setup.m_uploads.upload(cut.m_range, 0, pattern(96, 1));
    EXPECT_EQ(setup.m_uploads.used(), 96U);
    finish(setup);
    EXPECT_EQ(setup.m_uploads.used(), 0U);

    setup.m_uploads.upload(cut.m_range, 0, pattern(32, 1));
    EXPECT_EQ(setup.m_uploads.used(), 32U);
    EXPECT_EQ(setup.m_uploads.peak(), 96U);
    finish(setup);
    // Una copia por subida: grabar no repite las anteriores.
    EXPECT_EQ(calls_made().m_copies, 2U);
    setup.m_memory.free_piece(cut);
}

// El ejemplo del diagrama (docs/graphics/diagramas/subida.d2): la misma malla y el mismo pedazo,
// por las dos rutas.
TEST_F(UploaderTest, WritesTheDiagramExample) {
    std::string plans;
    std::string ranges;
    std::string copies;
    for (const route_request request : both_routes) {
        calls_made() = {};
        upload_setup setup{request};
        const bool is_direct = setup.m_memory.route() == upload_route::direct;
        const buffer mesh = setup.m_memory.create_buffer(256, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        const piece first = setup.m_memory.allocate_piece(100, 32);
        const piece second = setup.m_memory.allocate_piece(96, 32);
        setup.m_uploads.upload(mesh.m_range, 0, pattern(256, 1));
        setup.m_uploads.upload(second.m_range, 0, pattern(96, 1));

        plans += std::format("{}{}: {} vkAllocateMemory", plans.empty() ? "" : "\\n",
                             is_direct ? "directa" : "staging", calls_made().m_memories.size());
        // El reparto no depende de la ruta: se muestra una vez.
        if (is_direct) {
            ranges = std::format("malla: 256 bytes desde 0, en su VkBuffer\\npedazo 1: 100 bytes "
                                 "desde {}\\npedazo 2: 96 bytes desde {}",
                                 first.m_range.m_offset, second.m_range.m_offset);
        }
        const VkDeviceSize staged = setup.m_uploads.used();
        finish(setup);
        copies += std::format("{}{}: {} bytes en staging, {} copias", copies.empty() ? "" : "\\n",
                              is_direct ? "directa" : "staging", staged, calls_made().m_copies);

        setup.m_memory.free_piece(first);
        setup.m_memory.free_piece(second);
        setup.m_memory.destroy(mesh);
    }
    const std::string example = std::format(
        "# Generado por UploaderTest.WritesTheDiagramExample (tests/gpu/uploader_test.cpp),\n"
        "# con lavapipe. No se edita a mano.\n"
        "example_memory_plan: \"{}\" {{class: example}}\n"
        "example_buffer_range: \"{}\" {{class: example}}\n"
        "example_pending_copy: \"{}\" {{class: example}}\n",
        plans, ranges, copies);
    mz::test::expect_diagram_example("subida.ejemplo.d2", example, MZ_DIAGRAM_EXAMPLES_DIR,
                                     MZ_DIAGRAMS_DIR);
}

// La primera barrera que se grabó en el test.
VkMemoryBarrier2 &first_barrier() {
    static VkMemoryBarrier2 barrier{};
    return barrier;
}

VKAPI_ATTR void VKAPI_CALL recorded_barrier(VkCommandBuffer commands,
                                            const VkDependencyInfo *dependency) {
    if (first_barrier().sType != VK_STRUCTURE_TYPE_MEMORY_BARRIER_2) {
        first_barrier() = dependency->pMemoryBarriers[0];
    }
    fake_loader::real<PFN_vkCmdPipelineBarrier2>("vkCmdPipelineBarrier2")(commands, dependency);
}

// Sin esta barrera, la GPU podría leer los vértices antes de que la copia termine. Aquí nada
// dibuja, así que la validación de sincronización no lo notaría: se mira lo que se grabó.
TEST_F(UploaderTest, DrawingWaitsForTheCopies) {
    first_barrier() = {};
    fake_loader::replace("vkCmdPipelineBarrier2", &recorded_barrier);
    upload_setup setup{route_request::force_staging};
    const piece cut = setup.m_memory.allocate_piece(96, 32);
    setup.m_uploads.upload(cut.m_range, 0, pattern(96, 1));
    finish(setup);

    EXPECT_EQ(first_barrier().srcStageMask, VK_PIPELINE_STAGE_2_COPY_BIT);
    EXPECT_EQ(first_barrier().srcAccessMask, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    EXPECT_EQ(first_barrier().dstStageMask, VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT);
    EXPECT_EQ(first_barrier().dstAccessMask,
              VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT);
    setup.m_memory.free_piece(cut);
}

// --- Los errores del programador ---

TEST_F(UploaderDeathTest, AFullStagingAbortsWithItsPeak) {
    EXPECT_DEATH(
        {
            upload_setup setup{route_request::force_staging};
            const piece cut = setup.m_memory.allocate_piece(100'000, 32);
            setup.m_uploads.upload(cut.m_range, 0, pattern(40'000, 1));
            setup.m_uploads.upload(cut.m_range, 40'000, pattern(40'000, 1));
        },
        "staging de la GPU lleno: pide 40000 bytes, usa 40000 de 65536, pico 40000");
}

// Por las dos rutas: en la directa, el memcpy escribiría en el pedazo de al lado, y ASan no ve
// la memoria de Vulkan.
TEST_F(UploaderDeathTest, WritingOutsideTheRangeAborts) {
    for (const route_request request : both_routes) {
        EXPECT_DEATH(
            {
                upload_setup setup{request};
                const piece cut = setup.m_memory.allocate_piece(96, 32);
                setup.m_uploads.upload(cut.m_range, 64, pattern(33, 1));
            },
            "fuera de su tramo: 33 bytes desde 64, y el tramo mide 96");
        EXPECT_DEATH(
            {
                upload_setup setup{request};
                const piece cut = setup.m_memory.allocate_piece(96, 32);
                setup.m_uploads.upload(cut.m_range, 97, pattern(1, 1));
            },
            "fuera de su tramo: 1 bytes desde 97");
    }
}

TEST_F(UploaderDeathTest, UploadingNothingAborts) {
    EXPECT_DEATH(
        {
            upload_setup setup;
            const piece cut = setup.m_memory.allocate_piece(96, 32);
            setup.m_uploads.upload(cut.m_range, 0, {});
        },
        "0 bytes");
}

TEST_F(UploaderDeathTest, RecyclingBeforeRecordingAborts) {
    EXPECT_DEATH(
        {
            upload_setup setup{route_request::force_staging};
            const piece cut = setup.m_memory.allocate_piece(96, 32);
            setup.m_uploads.upload(cut.m_range, 0, pattern(96, 1));
            setup.m_uploads.recycle();
        },
        "1 subidas sin grabar");
}

} // namespace
