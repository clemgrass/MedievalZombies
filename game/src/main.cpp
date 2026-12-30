#include "embedded_shaders.h"
#include "models.h"

#include "mz/core/arena.h"
#include "mz/core/axes.h"
#include "mz/core/mat.h"
#include "mz/core/projection.h"
#include "mz/core/region.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"
#include "mz/gpu/frame_ring.h"
#include "mz/gpu/init_error.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"
#include "mz/gpu/surface.h"
#include "mz/gpu/swapchain.h"
#include "mz/gpu/uploader.h"
#include "mz/platform/context.h"
#include "mz/platform/event.h"
#include "mz/platform/message_box.h"
#include "mz/platform/vulkan.h"
#include "mz/platform/window.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/renderer/static_mesh.h"
#include "mz/renderer/window_blit.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>

namespace {

using mz::platform::event;
using mz::platform::event_type;
using mz::platform::message_kind;

constexpr std::string_view title = "MedievalZombies";

// Mientras no se dibuja (la ventana minimizada), el juego igual da una vuelta por frame:
// espera eventos hasta este tope. Lo que corre una vez por frame (el audio, cuando exista)
// sigue vivo, y la CPU casi no trabaja.
constexpr int idle_frame_ms = 16;

// El fondo: un gris azulado oscuro, el ambiente frío de la noche. En lineal: la GPU lo
// convierte a sRGB al escribirlo.
constexpr VkClearColorValue background{{0.02F, 0.03F, 0.05F, 1.0F}};

// Los datos de los modelos en la CPU, con lugar de sobra: los dos de hoy pesan 14 KB.
constexpr std::size_t models_size = std::size_t{1} << 20U;
// Cuántas subidas a la GPU caben en un frame: dos por malla.
constexpr std::uint32_t max_uploads = 8;

// La cámara, mientras nadie la maneja: gira dentro de la sala, alrededor del poste. La vuelta se
// cuenta en frames dibujados, así que dura 20 s a 60 fps.
// TODO(#121): que avance con el tiempo, cuando exista el game loop.
mz::core::mat4 orbiting_camera(std::uint64_t frame) {
    constexpr std::uint64_t frames_per_turn = 1200;
    constexpr float radius = 3.0F;
    constexpr float eye_height = 1.7F;
    constexpr mz::core::vec3 target{0.0F, 1.1F, 0.0F};
    constexpr float fov_y = std::numbers::pi_v<float> / 3.0F;
    constexpr float aspect = static_cast<float>(mz::renderer::internal_size.width) /
                             static_cast<float>(mz::renderer::internal_size.height);
    constexpr float near_plane = 0.1F;

    // El resto antes de pasar a float: con el número entero del frame, después de unas horas el
    // ángulo perdería precisión y la cámara avanzaría a saltos.
    const float turn = static_cast<float>(frame % frames_per_turn) / float{frames_per_turn};
    const float angle = turn * 2.0F * std::numbers::pi_v<float>;
    const mz::core::vec3 eye{radius * std::sin(angle), eye_height, -radius * std::cos(angle)};
    return mz::core::perspective_infinite_reverse_z(fov_y, aspect, near_plane) *
           mz::core::look_at(eye, target, mz::core::world_up);
}

// Lo que dicen los eventos del frame.
struct window_state {
    bool m_quit = false;
    bool m_minimized = false;
    bool m_resized = false;
};

void apply(const event &received, window_state &state) {
    switch (received.m_type) {
    case event_type::quit_requested:
        state.m_quit = true;
        break;
    case event_type::resized:
        state.m_resized = true;
        break;
    // Cuando exista la pausa, minimizar la abre, como Esc. Mientras está minimizada, el
    // juego no dibuja: nadie lo vería.
    case event_type::minimized:
        state.m_minimized = true;
        break;
    case event_type::restored:
        state.m_minimized = false;
        break;
    default:
        break;
    }
}

VkExtent2D pixels_of(const mz::platform::window &target) {
    const mz::platform::pixel_size size = target.size_in_pixels();
    return {.width = size.m_width, .height = size.m_height};
}

// El texto de un mensaje, armado en la pila.
using message_buffer = std::array<char, 1024>;

void print(std::FILE *stream, std::string_view text) {
    std::fprintf(stream, "%.*s\n", static_cast<int>(text.size()), text.data());
}

// Un error que no deja arrancar: a stderr y en un cuadro, para quien abrió el juego sin una
// terminal. Si el cuadro no se puede mostrar (sin pantalla), queda stderr. Devuelve el
// código de salida.
// TODO(#122): también al log, cuando exista.
int fail(std::string_view message) {
    print(stderr, message);
    static_cast<void>(mz::platform::show_message(message_kind::error, title, message));
    return 1;
}

// Un error de platform: lo que se intentaba, y el motivo que dejó SDL.
int fail_platform(std::string_view what) {
    message_buffer buffer{};
    const std::string_view reason = mz::platform::last_error();
    const auto written = std::format_to_n(buffer.data(), static_cast<std::ptrdiff_t>(buffer.size()),
                                          "{}: {}", what, reason);
    return fail({buffer.data(), written.out});
}

} // namespace

int main() {
    // Cada objeto se declara después de aquel del que depende: se destruyen en el orden
    // inverso, el dispositivo primero y el context al final.
    std::optional<mz::platform::context> platform = mz::platform::context::create();
    if (!platform) {
        return fail_platform("No se pudo iniciar la plataforma");
    }
    const std::optional<mz::platform::vulkan_library> library =
        mz::platform::vulkan_library::load(*platform);
    if (!library) {
        return fail_platform("No se encontró Vulkan. Revisa que el driver de la GPU esté "
                             "instalado");
    }
    const std::optional<mz::platform::window> main_window =
        mz::platform::window::create(*platform, "MedievalZombies", 1280, 720);
    if (!main_window) {
        return fail_platform("No se pudo crear la ventana");
    }

    message_buffer buffer{};
    const auto vulkan = mz::gpu::instance::create(library->get_instance_proc_addr(),
                                                  library->instance_extensions());
    if (!vulkan) {
        return fail(mz::gpu::describe(vulkan.error(), buffer));
    }
    const VkSurfaceKHR window_surface = main_window->create_vulkan_surface(vulkan.value().handle());
    if (window_surface == VK_NULL_HANDLE) {
        return fail_platform("No se pudo crear la superficie de Vulkan de la ventana");
    }
    const mz::gpu::surface target{vulkan.value(), window_surface};
    const auto gpu = mz::gpu::device::create(vulkan.value(), target);
    if (!gpu) {
        return fail(mz::gpu::describe(gpu.error(), buffer));
    }

    // TODO(#122): al log, cuando exista.
    std::printf("GPU: %.*s\n", static_cast<int>(gpu.value().name().size()),
                gpu.value().name().data());
    // Una GPU mejor que no cumplía, y el juego va a correr en otra: se avisa y se sigue.
    if (const std::string_view warning = mz::gpu::describe_skipped(gpu.value(), buffer);
        !warning.empty()) {
        print(stderr, warning);
        static_cast<void>(mz::platform::show_message(message_kind::warning, title, warning));
    }

    // Toda la memoria de la GPU que usa el juego se pide aquí. Si no alcanza, falla al arrancar y
    // no en medio de una partida.
    auto bookkeeping_block =
        mz::core::region::create("memoria de la GPU", mz::gpu::allocator::bookkeeping_size);
    if (!bookkeeping_block) {
        return fail("No hay memoria suficiente para iniciar el juego.");
    }
    mz::core::arena bookkeeping{std::move(bookkeeping_block).value()};
    auto gpu_memory = mz::gpu::allocator::create(vulkan.value(), gpu.value(), bookkeeping);
    if (!gpu_memory) {
        return fail(mz::gpu::describe(gpu_memory.error(), buffer));
    }
    // TODO(#122): al log, cuando exista.
    print(stdout, gpu_memory.value().route() == mz::gpu::upload_route::direct
                      ? "Memoria de la GPU: la CPU escribe directo"
                      : "Memoria de la GPU: se copia desde un staging");

    // Los modelos se leen y se validan antes del primer frame, y quedan en la CPU todo el programa.
    auto models_block = mz::core::region::create("modelos", models_size);
    if (!models_block) {
        return fail("No hay memoria suficiente para iniciar el juego.");
    }
    mz::core::arena models_memory{std::move(models_block).value()};
    const auto models = mz::game::load_models(models_memory, buffer);
    if (!models) {
        return fail(models.error());
    }

    // Lo que se escribe en cada frame: la cámara y la posición de cada objeto.
    mz::gpu::frame_ring ring{gpu_memory.value().frame_memory(),
                             gpu_memory.value().frame_alignment()};

    // La imagen de 640×360 donde se dibuja el juego, y lo que dibuja en ella.
    const mz::renderer::frame_target scene =
        mz::renderer::frame_target::create(gpu.value(), gpu_memory.value());
    const mz::renderer::mesh_pass meshes = mz::renderer::mesh_pass::create(
        gpu.value(), gpu_memory.value(), mz::game::mesh_vert(), mz::game::mesh_frag());

    // Aquí las mallas quedan escritas, o anotadas para copiar: el primer frame graba esas copias
    // antes de dibujar. Desde aquí nada puede hacer fallar el arranque.
    mz::gpu::uploader uploads{gpu.value(), bookkeeping, gpu_memory.value().staging(), max_uploads};
    const mz::renderer::static_mesh room =
        mz::renderer::upload_mesh(gpu_memory.value(), uploads, models.value().m_room);
    const mz::renderer::static_mesh training_post =
        mz::renderer::upload_mesh(gpu_memory.value(), uploads, models.value().m_training_post);
    // Los dos, en el origen: el poste está parado en el centro de la sala.
    const std::array objects{
        mz::renderer::mesh_instance{.m_mesh = &room, .m_transform = {}},
        mz::renderer::mesh_instance{.m_mesh = &training_post, .m_transform = {}}};

    mz::gpu::swapchain output =
        mz::gpu::swapchain::create(vulkan.value(), gpu.value(), target, pixels_of(*main_window));
    // Se destruye primero: al destruirse espera a que la GPU termine (vkDeviceWaitIdle), y
    // después se destruye todo lo demás, en orden inverso.
    mz::gpu::frame_loop frames = mz::gpu::frame_loop::create(gpu.value());

    // Sale solo con el aviso de cierre: el botón o el atajo del compositor, o Ctrl+C. Esc no
    // cierra el juego: va a abrir la pausa.
    window_state state;
    bool drawing = true;
    while (true) {
        // Sin dibujar, nada frena la vuelta (con FIFO la frena el vsync): se espera el
        // próximo evento, hasta un frame.
        if (!drawing) {
            if (const std::optional<event> received = platform->wait_event(idle_frame_ms)) {
                apply(*received, state);
            }
        }
        while (const std::optional<event> received = platform->poll_event()) {
            apply(*received, state);
        }
        if (state.m_quit) {
            break;
        }

        // Tamaño 0: en Windows, la ventana minimizada. Un swapchain no puede medir 0.
        const VkExtent2D size = pixels_of(*main_window);
        drawing = !state.m_minimized && size.width != 0 && size.height != 0;
        if (!drawing) {
            continue;
        }
        // En Wayland, cambiar el tamaño no hace que la presentación avise: el swapchain se
        // recrea con el evento.
        if (std::exchange(state.m_resized, false)) {
            output.recreate(size);
        }

        const std::optional<mz::gpu::frame> current = frames.begin(output);
        if (!current) {
            output.recreate(size);
            continue;
        }
        ring.begin_frame(current->m_slot);
        // Va fuera de begin() y end(): dentro de una pasada no se puede copiar.
        uploads.record(current->m_commands);
        scene.begin(current->m_commands, background);
        meshes.record(current->m_commands, ring, orbiting_camera(frames.started()), objects);
        scene.end(current->m_commands);
        mz::renderer::record_blit(gpu.value(), *current, scene);
        ring.end_frame();
        if (frames.end(*current, output, mz::renderer::blit_waits_image_at) ==
            mz::gpu::present_result::recreate_swapchain) {
            output.recreate(size);
        }
        MZ_FRAME_MARK();
    }

    // La GPU puede estar dibujando el último frame: se la espera antes de soltar las mallas.
    frames.finish();
    mz::renderer::destroy_mesh(gpu_memory.value(), training_post);
    mz::renderer::destroy_mesh(gpu_memory.value(), room);
    return 0;
}
