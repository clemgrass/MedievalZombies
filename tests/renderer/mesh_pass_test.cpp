// La pasada de las mallas, con lavapipe: se dibuja en la imagen de 640×360 y se leen sus píxeles.
// La luz le da un tono distinto a cada dirección, así que el tono de un píxel dice qué cara se ve.

#include "fake_loader.h"
#include "gpu_test.h"
#include "memory_test.h"
#include "renderer_test.h"

#include "mz/core/asset_format.h"
#include "mz/core/mat.h"
#include "mz/core/mesh_format.h"
#include "mz/core/mesh_view.h"
#include "mz/core/vec.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/frame_ring.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/swapchain.h"
#include "mz/gpu/uploader.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/renderer/piece_mesh.h"
#include "mz/renderer/static_mesh.h"
#include "mz/renderer/window_blit.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using mz::core::mat4;
using mz::core::vec3;
using mz::core::vec4;
using mz::gpu::frame;
using mz::gpu::frame_loop;
using mz::gpu::frame_ring;
using mz::gpu::route_request;
using mz::gpu::swapchain;
using mz::gpu::uploader;
using mz::gpu::validation_warnings;
using mz::renderer::frame_target;
using mz::renderer::internal_size;
using mz::renderer::mesh_instance;
using mz::renderer::mesh_pass;
using mz::renderer::piece_data;
using mz::renderer::piece_mesh;
using mz::renderer::static_mesh;

class MeshPassTest : public MemoryTest {};
class MeshPassDeathTest : public MemoryTest {};
class PieceMeshTest : public MemoryTest {};
class StaticMeshTest : public MemoryTest {};

constexpr VkClearColorValue background{{1.0F, 0.0F, 1.0F, 1.0F}};
constexpr pixel empty_pixel{.m_red = 255, .m_green = 0, .m_blue = 255};

constexpr vec3 center{0.0F, 0.0F, 0.0F};

constexpr mz::gpu::allocator_sizes test_sizes{.m_permanent = 4 * 1024 * kib,
                                              .m_pieces = 64 * kib,
                                              .m_staging = 64 * kib,
                                              .m_frame = 64 * kib,
                                              .m_max_permanent = 16,
                                              .m_max_pieces = 16};

struct mesh_setup : memory_setup {
    explicit mesh_setup(route_request request = route_request::automatic)
        : memory_setup(request, test_sizes) {}

    frame_ring m_ring{m_memory.frame_memory(), m_memory.frame_alignment()};
    uploader m_uploads{m_gpu, m_bookkeeping, m_memory.staging(), 8};
    frame_target m_scene = frame_target::create(m_gpu, m_memory);
    mesh_pass m_pass = mesh_pass_for(m_gpu, m_memory);
};

// La imagen del juego, después de dibujar.
struct picture {
    std::vector<std::byte> m_bytes;

    [[nodiscard]] pixel at(std::uint32_t x, std::uint32_t y) const {
        const std::size_t first = ((std::size_t{y} * internal_size.width) + x) * 4;
        return {.m_red = std::to_integer<int>(m_bytes[first]),
                .m_green = std::to_integer<int>(m_bytes[first + 1]),
                .m_blue = std::to_integer<int>(m_bytes[first + 2])};
    }
    [[nodiscard]] pixel middle() const {
        return at(internal_size.width / 2, internal_size.height / 2);
    }
    [[nodiscard]] std::uint32_t count(const pixel &color) const {
        std::uint32_t found = 0;
        for (std::uint32_t y = 0; y < internal_size.height; ++y) {
            for (std::uint32_t x = 0; x < internal_size.width; ++x) {
                found += alike(at(x, y), color) ? 1U : 0U;
            }
        }
        return found;
    }
};

constexpr std::uint32_t pixel_count = internal_size.width * internal_size.height;

std::string text(const pixel &color) {
    return std::format("({}, {}, {})", color.m_red, color.m_green, color.m_blue);
}

// Dibuja los objetos en un frame, con las subidas pendientes antes, y lee la imagen.
picture drawn(mesh_setup &setup, const mat4 &view_projection,
              std::span<const mesh_instance> objects) {
    setup.m_ring.begin_frame(0);
    run_on_gpu(setup.m_gpu, [&](VkCommandBuffer commands) {
        setup.m_uploads.record(commands);
        setup.m_scene.begin(commands, background);
        setup.m_pass.record(commands, setup.m_ring, view_projection, objects);
        setup.m_scene.end(commands);
    });
    setup.m_ring.end_frame();

    // En otro envío, ya terminado el primero: no hace falta otra barrera.
    const std::size_t size = std::size_t{pixel_count} * 4;
    const mz::gpu::buffer copy = setup.m_memory.create_buffer(size, 0);
    run_on_gpu(setup.m_gpu, [&](VkCommandBuffer commands) {
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = {
            .width = internal_size.width, .height = internal_size.height, .depth = 1};
        fake_loader::real<PFN_vkCmdCopyImageToBuffer>("vkCmdCopyImageToBuffer")(
            commands, setup.m_scene.color(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            copy.m_range.m_handle, 1, &region);
    });
    picture taken;
    if (copy.m_range.m_mapped != nullptr) {
        const std::span<const std::byte> bytes{copy.m_range.m_mapped, size};
        taken.m_bytes.assign(bytes.begin(), bytes.end());
    } else {
        // El primer bloque que pide el allocator es el permanente.
        taken.m_bytes = read_block(setup.m_gpu, 0, copy.m_place.m_offset, size);
    }
    setup.m_memory.destroy(copy);
    return taken;
}

// El tono de una cara, con la luz de shaders/mesh.frag.
pixel tone_of(vec3 normal) {
    constexpr vec3 to_light{4.0F / 9.0F, 8.0F / 9.0F, 1.0F / 9.0F};
    const int level = to_srgb(0.6 * (0.5 + (0.5 * static_cast<double>(dot(normal, to_light)))));
    return {.m_red = level, .m_green = level, .m_blue = level};
}

// Escala pareja y después traslada.
mat4 placed(vec3 position, float scale) {
    return {vec4{scale, 0.0F, 0.0F, 0.0F}, vec4{0.0F, scale, 0.0F, 0.0F},
            vec4{0.0F, 0.0F, scale, 0.0F}, vec4{position.m_x, position.m_y, position.m_z, 1.0F}};
}

// Si dos caras tuvieran el mismo tono, los tests de abajo no sabrían cuál ven.
TEST_F(MeshPassTest, EveryFaceHasItsOwnTone) {
    for (std::size_t i = 0; i < face_normals.size(); ++i) {
        for (std::size_t j = i + 1; j < face_normals.size(); ++j) {
            EXPECT_FALSE(alike(tone_of(face_normals[i]), tone_of(face_normals[j])))
                << "caras " << i << " y " << j;
        }
    }
}

// El test del front face. Con el valor al revés se verían las caras de adentro, con la
// misma silueta. Desde afuera y de frente, un cubo muestra una sola cara: cualquier otro tono en
// la imagen es un error.
TEST_F(MeshPassTest, ShowsOnlyTheFaceThatLooksAtTheCamera) {
    mesh_setup setup;
    const static_mesh box =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube().view());
    for (const vec3 normal : face_normals) {
        SCOPED_TRACE(testing::Message()
                     << "cara (" << normal.m_x << ", " << normal.m_y << ", " << normal.m_z << ")");
        const std::array objects{mesh_instance{.m_mesh = &box, .m_transform = {}}};
        const picture taken = drawn(setup, camera_at(normal * 3.0F, center), objects);

        EXPECT_TRUE(alike(taken.middle(), tone_of(normal))) << text(taken.middle());
        const std::uint32_t face = taken.count(tone_of(normal));
        EXPECT_GT(face, 0U);
        EXPECT_EQ(face + taken.count(empty_pixel), pixel_count);
    }
    mz::renderer::destroy_mesh(setup.m_memory, box);
}

// La prueba de reverse-Z: no importa en qué orden se dibujen. Con la comparación al revés, o la
// profundidad limpia en 1, se vería el de atrás, o nada.
TEST_F(MeshPassTest, TheNearerObjectHidesTheFarther) {
    mesh_setup setup;
    constexpr vec3 near_paint{1.0F, 0.0F, 0.0F};
    constexpr vec3 far_paint{-1.0F, 0.0F, 0.0F};
    const static_mesh near_box =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube(near_paint).view());
    const static_mesh far_box =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube(far_paint).view());
    // El de atrás es más grande: asoma alrededor del otro.
    const mesh_instance nearer{.m_mesh = &near_box,
                               .m_transform = placed({0.0F, 0.0F, 1.0F}, 1.0F)};
    const mesh_instance farther{.m_mesh = &far_box,
                                .m_transform = placed({0.0F, 0.0F, -3.0F}, 5.0F)};
    const mat4 camera = camera_at({0.0F, 0.0F, 5.0F}, center);

    const picture near_first = drawn(setup, camera, std::array{nearer, farther});
    const picture far_first = drawn(setup, camera, std::array{farther, nearer});

    EXPECT_TRUE(alike(near_first.middle(), tone_of(near_paint)));
    EXPECT_GT(near_first.count(tone_of(far_paint)), 0U);
    EXPECT_EQ(near_first.m_bytes, far_first.m_bytes);
    mz::renderer::destroy_mesh(setup.m_memory, far_box);
    mz::renderer::destroy_mesh(setup.m_memory, near_box);
}

// Una GPU dedicada copia la malla desde el staging; una integrada la lee donde la dejó la CPU.
TEST_F(MeshPassTest, BothRoutesDrawTheSame) {
    std::vector<picture> taken;
    for (const route_request request : both_routes) {
        calls_made() = {};
        mesh_setup setup{request};
        const static_mesh box =
            mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube().view());
        const std::array objects{mesh_instance{.m_mesh = &box, .m_transform = {}}};
        taken.push_back(drawn(setup, camera_at({2.0F, 1.5F, 2.5F}, center), objects));
        EXPECT_EQ(calls_made().m_copies, request == route_request::automatic ? 0U : 2U);
        mz::renderer::destroy_mesh(setup.m_memory, box);
    }
    // Desde una esquina se ven tres caras.
    EXPECT_GT(taken[0].count(tone_of({1.0F, 0.0F, 0.0F})), 0U);
    EXPECT_GT(taken[0].count(tone_of({0.0F, 1.0F, 0.0F})), 0U);
    EXPECT_GT(taken[0].count(tone_of({0.0F, 0.0F, 1.0F})), 0U);
    EXPECT_EQ(taken[0].m_bytes, taken[1].m_bytes);
}

// El cubo, repartido como un pedazo: las tres primeras caras son índices sobre los vértices del
// modelo, y las otras tres, copias propias con sus índices contados desde 0.
struct split_cube {
    test_mesh m_model = cube();
    std::vector<std::uint16_t> m_model_indices;
    std::vector<mz::core::mesh_vertex> m_vertices{m_model.m_vertices.begin() + 12,
                                                  m_model.m_vertices.end()};
    std::vector<std::uint16_t> m_indices;

    split_cube() {
        for (std::size_t i = 0; i < m_model.m_indices.size(); ++i) {
            const auto index = static_cast<std::uint16_t>(m_model.m_indices[i]);
            if (i < 18) {
                m_model_indices.push_back(index);
            } else {
                m_indices.push_back(static_cast<std::uint16_t>(index - 12));
            }
        }
    }
    [[nodiscard]] piece_data data() const {
        return {
            .m_vertices = m_vertices, .m_model_indices = m_model_indices, .m_indices = m_indices};
    }
};

// Las dos partes juntas son el objeto entero. Desde dos esquinas opuestas se ven las seis caras.
TEST_F(MeshPassTest, APieceDrawsItsTwoParts) {
    const split_cube parts;
    for (const route_request request : both_routes) {
        calls_made() = {};
        mesh_setup setup{request};
        const static_mesh model =
            mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, parts.m_model.view());
        const piece_mesh piece =
            mz::renderer::upload_piece(setup.m_memory, setup.m_uploads, parts.data());
        for (const vec3 eye : {vec3{2.0F, 1.5F, 2.5F}, vec3{-2.0F, -1.5F, -2.5F}}) {
            const std::array entire{mesh_instance{.m_mesh = &model, .m_transform = {}}};
            const std::array split{
                mesh_instance{.m_mesh = &model, .m_piece = &piece, .m_transform = {}}};
            const picture whole = drawn(setup, camera_at(eye, center), entire);
            const picture pieces = drawn(setup, camera_at(eye, center), split);
            EXPECT_LT(whole.count(empty_pixel), pixel_count);
            EXPECT_EQ(whole.m_bytes, pieces.m_bytes);
        }
        setup.m_memory.free_piece(piece.m_memory);
        mz::renderer::destroy_mesh(setup.m_memory, model);
    }
}

// Una cáscara que el plano no cruzó no tiene vértices propios, y un pedazo chico puede no tener
// ningún triángulo entero del modelo. La cara 0 mira a +X y la 3, a −Y.
TEST_F(MeshPassTest, APieceCanHaveASinglePart) {
    const split_cube parts;
    for (const route_request request : both_routes) {
        calls_made() = {};
        mesh_setup setup{request};
        const static_mesh model =
            mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, parts.m_model.view());
        piece_data only_model = parts.data();
        only_model.m_vertices = {};
        only_model.m_indices = {};
        piece_data only_own = parts.data();
        only_own.m_model_indices = {};
        const piece_mesh from_model =
            mz::renderer::upload_piece(setup.m_memory, setup.m_uploads, only_model);
        const piece_mesh own =
            mz::renderer::upload_piece(setup.m_memory, setup.m_uploads, only_own);

        const mat4 from_right = camera_at({3.0F, 0.0F, 0.0F}, center);
        const mat4 from_below = camera_at({0.0F, -3.0F, 0.0F}, center);
        const std::array first{
            mesh_instance{.m_mesh = &model, .m_piece = &from_model, .m_transform = {}}};
        const std::array second{
            mesh_instance{.m_mesh = &model, .m_piece = &own, .m_transform = {}}};
        EXPECT_TRUE(alike(drawn(setup, from_right, first).middle(), tone_of(face_normals[0])));
        EXPECT_EQ(drawn(setup, from_below, first).count(tone_of(face_normals[3])), 0U);
        EXPECT_TRUE(alike(drawn(setup, from_below, second).middle(), tone_of(face_normals[3])));
        EXPECT_EQ(drawn(setup, from_right, second).count(tone_of(face_normals[0])), 0U);

        setup.m_memory.free_piece(own.m_memory);
        setup.m_memory.free_piece(from_model.m_memory);
        mz::renderer::destroy_mesh(setup.m_memory, model);
    }
}

// La cadena entera, de Blender a los píxeles: si el exportador o el cocinador dieran vuelta los
// triángulos, aquí se vería el lado de adentro. La placa está en el frente del poste, en −Z.
TEST_F(MeshPassTest, TheCookedPostShowsItsFront) {
    const std::vector<std::byte> bytes =
        mz::test::read_file(std::string{MZ_COOKED_MODELS} + "/training_post.mzasset");
    const auto post = mz::core::read_mesh(mz::core::read_asset(bytes).value());
    ASSERT_TRUE(post.has_value());

    mesh_setup setup;
    const static_mesh mesh =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, post.value());
    const std::array objects{mesh_instance{.m_mesh = &mesh, .m_transform = {}}};
    const picture taken = drawn(setup, camera_at({0.0F, 1.5F, -3.0F}, {0.0F, 1.5F, 0.0F}), objects);
    EXPECT_TRUE(alike(taken.middle(), tone_of({0.0F, 0.0F, -1.0F}))) << text(taken.middle());
    mz::renderer::destroy_mesh(setup.m_memory, mesh);
}

TEST_F(MeshPassTest, WithoutObjectsOnlyTheBackgroundIsLeft) {
    mesh_setup setup;
    const picture taken = drawn(setup, camera_at({0.0F, 0.0F, 3.0F}, center), {});
    EXPECT_EQ(taken.count(empty_pixel), pixel_count);
}

// El tope entra entero: el último objeto se dibuja con su propia matriz.
TEST_F(MeshPassTest, TheLastObjectThatFitsIsDrawn) {
    mesh_setup setup;
    const static_mesh box =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube().view());
    // Todos detrás de la cámara, menos el último.
    std::vector<mesh_instance> objects(
        mesh_pass::max_objects, {.m_mesh = &box, .m_transform = placed({0.0F, 0.0F, 50.0F}, 1.0F)});
    objects.back().m_transform = {};
    const picture taken = drawn(setup, camera_at({0.0F, 0.0F, 3.0F}, center), objects);
    EXPECT_TRUE(alike(taken.middle(), tone_of({0.0F, 0.0F, 1.0F})));
    mz::renderer::destroy_mesh(setup.m_memory, box);
}

TEST_F(MeshPassDeathTest, MoreObjectsThanFitAborts) {
    mesh_setup setup;
    const static_mesh box =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube().view());
    const std::vector<mesh_instance> objects(mesh_pass::max_objects + 1,
                                             {.m_mesh = &box, .m_transform = {}});
    EXPECT_DEATH(static_cast<void>(drawn(setup, camera_at({0.0F, 0.0F, 3.0F}, center), objects)),
                 "257 objetos");
    mz::renderer::destroy_mesh(setup.m_memory, box);
}

TEST_F(MeshPassTest, MovingLeavesTheSourceEmpty) {
    mesh_setup setup;
    mesh_pass first = mesh_pass_for(setup.m_gpu, setup.m_memory);
    // Si el origen todavía destruyera algo, la validación abortaría.
    const mesh_pass moved = std::move(first);
    setup.m_ring.begin_frame(0);
    run_on_gpu(setup.m_gpu, [&](VkCommandBuffer commands) {
        setup.m_scene.begin(commands, background);
        moved.record(commands, setup.m_ring, {}, {});
        setup.m_scene.end(commands);
    });
    setup.m_ring.end_frame();
}

// Más frames que imágenes y que frames en vuelo.
constexpr int many_frames = 12;

// Como el juego: la malla sube en el primer frame y la cámara cambia en cada uno. Sin un solo
// mensaje de la validación, con la de sincronización activa. Los errores abortarían.
TEST_F(MeshPassTest, DrawsManyFramesWithoutWarnings) {
    const std::uint32_t before = validation_warnings();
    for (const route_request request : both_routes) {
        calls_made() = {};
        mesh_setup setup{request};
        const static_mesh box =
            mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube().view());
        const std::array objects{mesh_instance{.m_mesh = &box, .m_transform = {}}};
        swapchain output = swapchain::create(setup.m_vulkan.m_instance, setup.m_gpu,
                                             setup.m_vulkan.m_surface, internal_size);
        frame_loop frames = frame_loop::create(setup.m_gpu);
        for (int i = 0; i < many_frames; ++i) {
            const std::optional<frame> current = frames.begin(output);
            if (!current) {
                FAIL() << "No se pudo empezar el frame " << i << ".";
            }
            setup.m_ring.begin_frame(current->m_slot);
            setup.m_uploads.record(current->m_commands);
            setup.m_scene.begin(current->m_commands, background);
            setup.m_pass.record(current->m_commands, setup.m_ring,
                                camera_at({static_cast<float>(i) * 0.1F, 0.0F, 3.0F}, center),
                                objects);
            setup.m_scene.end(current->m_commands);
            mz::renderer::record_blit(setup.m_gpu, *current, setup.m_scene);
            setup.m_ring.end_frame();
            EXPECT_EQ(frames.end(*current, output, mz::renderer::blit_waits_image_at),
                      mz::gpu::present_result::presented);
        }
        frames.finish();
        mz::renderer::destroy_mesh(setup.m_memory, box);
    }
    EXPECT_EQ(validation_warnings(), before);
}

// Cuánto pide un pedazo, para reservar de una vez el staging de todos los de un frame.
TEST_F(PieceMeshTest, UploadsExactlyWhatItSays) {
    const split_cube parts;
    EXPECT_EQ(mz::renderer::upload_size(parts.data()), 12U * 32U + 18U * 2U + 18U * 2U);

    mesh_setup setup{route_request::force_staging};
    const piece_mesh piece =
        mz::renderer::upload_piece(setup.m_memory, setup.m_uploads, parts.data());
    EXPECT_EQ(setup.m_uploads.used(), mz::renderer::upload_size(parts.data()));
    EXPECT_EQ(setup.m_memory.pieces().resource_count(), 1U);
    setup.m_memory.free_piece(piece.m_memory);
}

TEST_F(StaticMeshTest, ReturnsItsMemory) {
    mesh_setup setup;
    const std::uint32_t before = setup.m_memory.permanent().resource_count();
    const static_mesh box =
        mz::renderer::upload_mesh(setup.m_memory, setup.m_uploads, cube().view());
    EXPECT_EQ(box.m_index_count, 36U);
    EXPECT_EQ(setup.m_memory.permanent().resource_count(), before + 2);
    mz::renderer::destroy_mesh(setup.m_memory, box);
    EXPECT_EQ(setup.m_memory.permanent().resource_count(), before);
}

} // namespace
