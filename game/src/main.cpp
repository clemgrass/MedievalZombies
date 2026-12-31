#include "cvar_arguments.h"
#include "drawing.h"
#include "embedded_shaders.h"
#include "gpu_pieces.h"
#include "input_trace.h"
#include "models.h"

#include "mz/core/arena.h"
#include "mz/core/axes.h"
#include "mz/core/cvar.h"
#include "mz/core/game_loop.h"
#include "mz/core/mat.h"
#include "mz/core/projection.h"
#include "mz/core/region.h"
#include "mz/core/scratch.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"
#include "mz/game/cutting.h"
#include "mz/game/game_world.h"
#include "mz/game/simulation.h"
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
#include "mz/input/action.h"
#include "mz/input/action_map.h"
#include "mz/input/controls.h"
#include "mz/input/pending_input.h"
#include "mz/platform/context.h"
#include "mz/platform/event.h"
#include "mz/platform/message_box.h"
#include "mz/platform/vulkan.h"
#include "mz/platform/window.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/renderer/static_mesh.h"
#include "mz/renderer/window_blit.h"
#include "mz/slicing/piece_store.h"

#include <vulkan/vulkan_core.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <numbers>
#include <optional>
#include <span>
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

// Los pedazos: 32 MiB en docs/performance/presupuestos.md, la mitad en la CPU y la mitad en la GPU,
// porque cada uno está en las dos.
constexpr std::uint32_t max_pieces = 128;
constexpr mz::gpu::allocator_sizes gpu_sizes{.m_pieces = std::uint32_t{16} << 20U};
static_assert(mz::game::gpu_pieces::max_allocated(max_pieces) <= gpu_sizes.m_max_pieces);
// El tope de lo que existe es menor que el bloque de la GPU: ahí ocupan lugar, además, los que ya
// murieron y esperan a que la GPU termine con ellos, y los huecos que quedan entre unos y otros.
constexpr std::uint32_t pieces_geometry_size = std::uint32_t{10} << 20U;
static_assert(pieces_geometry_size < gpu_sizes.m_pieces);
// La geometría y los datos de su reparto.
constexpr std::size_t pieces_size = std::size_t{pieces_geometry_size} + (std::size_t{1} << 20U);

// Cuántas subidas a la GPU caben en un frame: las de todos los pedazos. Al arrancar son menos, dos
// por malla.
constexpr std::uint32_t max_uploads = mz::game::gpu_pieces::max_uploads(max_pieces);
// Los datos del reparto de la memoria de la GPU, la lista de subidas y la de los pedazos.
constexpr std::size_t bookkeeping_size =
    mz::gpu::allocator::bookkeeping_size + (std::size_t{64} << 10U);

// Lo que mide cada arena temporal: la del paso, la del frame y las dos scratch. Hoy sobra: se
// ajusta midiendo, dentro de los 16 MiB de docs/performance/presupuestos.md.
constexpr std::size_t temporary_arena_size = std::size_t{4} << 20U;
// El ECS entero, para esta cantidad de entidades.
constexpr std::uint32_t max_entities = 4096;
constexpr std::size_t world_size = std::size_t{1} << 20U;
// La cola del input: 2048 eventos de 32 bytes, y lugar para alinearla.
constexpr std::size_t input_size = std::size_t{68} << 10U;
static_assert(input_size > mz::input::pending_input::max_events * sizeof(event));

// Hasta 3,5 m: la pared está a 4 m del poste.
MZ_CVAR mz::core::cvar<float> orbit_radius{
    {.m_name = "game.orbit_radius",
     .m_default = 3.0F,
     .m_min = 1.0F,
     .m_max = 3.5F,
     .m_affects = mz::core::cvar_affects::presentation,
     .m_description = "Distancia de la cámara al poste, en metros"}};

// La cámara, mientras nadie la maneja: da una vuelta cada 20 s dentro de la sala, alrededor del
// poste. No es parte de la simulación: sale del reloj, una vez por frame.
mz::core::mat4 orbiting_camera(std::uint64_t now_ns) {
    constexpr std::uint64_t turn_ns = 20'000'000'000;
    const float radius = orbit_radius.get();
    constexpr float eye_height = 1.7F;
    constexpr mz::core::vec3 target{0.0F, 1.1F, 0.0F};
    constexpr float fov_y = std::numbers::pi_v<float> / 3.0F;
    constexpr float aspect = static_cast<float>(mz::renderer::internal_size.width) /
                             static_cast<float>(mz::renderer::internal_size.height);
    constexpr float near_plane = 0.1F;

    // El resto antes de pasar a float: con la hora entera, el ángulo perdería precisión y la
    // cámara avanzaría a saltos.
    const float turn = static_cast<float>(now_ns % turn_ns) / static_cast<float>(turn_ns);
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

int main(int argc, char **argv) {
    // Sin el primero, que es el nombre del programa. La lista puede llegar vacía.
    const std::span<char *const> arguments{argv, static_cast<std::size_t>(argc)};
    if (!mz::game::apply_cvars(arguments.subspan(arguments.empty() ? 0 : 1))) {
        return 1;
    }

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
    std::optional<mz::platform::window> main_window =
        mz::platform::window::create(*platform, "MedievalZombies", 1280, 720);
    if (!main_window) {
        return fail_platform("No se pudo crear la ventana");
    }
    // Nada se guía todavía con el mouse, y sin un menú de pausa el cursor quedaría encerrado: solo
    // lo captura la traza.
    const bool trace_input = mz::game::input_trace_requested();
    if (trace_input && !main_window->set_relative_mouse(true)) {
        return fail_platform("No se pudo capturar el mouse");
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
    auto bookkeeping_block = mz::core::region::create("memoria de la GPU", bookkeeping_size);
    if (!bookkeeping_block) {
        return fail("No hay memoria suficiente para iniciar el juego.");
    }
    mz::core::arena bookkeeping{std::move(bookkeeping_block).value()};
    auto gpu_memory =
        mz::gpu::allocator::create(vulkan.value(), gpu.value(), bookkeeping, gpu_sizes);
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

    // El mundo, los pedazos, el input y la memoria temporal.
    auto world_block = mz::core::region::create("mundo", world_size);
    auto pieces_block = mz::core::region::create("pedazos", pieces_size);
    auto input_block = mz::core::region::create("input", input_size);
    auto step_block = mz::core::region::create("arena del paso", temporary_arena_size);
    auto frame_block = mz::core::region::create("arena del frame", temporary_arena_size);
    auto first_scratch = mz::core::region::create("primera arena scratch", temporary_arena_size);
    auto second_scratch = mz::core::region::create("segunda arena scratch", temporary_arena_size);
    if (!world_block || !pieces_block || !input_block || !step_block || !frame_block ||
        !first_scratch || !second_scratch) {
        return fail("No hay memoria suficiente para iniciar el juego.");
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
    mz::game::model_meshes model_meshes{};
    for (std::size_t i = 0; i < model_meshes.size(); ++i) {
        model_meshes[i] = mz::renderer::upload_mesh(gpu_memory.value(), uploads, models.value()[i]);
    }
    mz::game::gpu_pieces drawn_pieces{bookkeeping, max_pieces};

    // La simulación, que no sabe nada de lo de arriba.
    const mz::game::sliceable_meshes meshes_to_slice = mz::game::meshes_to_slice(models.value());
    mz::core::arena pieces_memory{std::move(pieces_block).value()};
    mz::slicing::piece_store pieces{pieces_memory, pieces_geometry_size, max_pieces};
    mz::core::scratch_arenas scratch{std::move(first_scratch).value(),
                                     std::move(second_scratch).value()};
    mz::core::arena world_memory{std::move(world_block).value()};
    mz::game::game_world world{world_memory, max_entities};
    mz::game::create_scene(world);

    mz::gpu::swapchain output =
        mz::gpu::swapchain::create(vulkan.value(), gpu.value(), target, pixels_of(*main_window));
    // Se destruye primero: al destruirse espera a que la GPU termine (vkDeviceWaitIdle), y
    // después se destruye todo lo demás, en orden inverso.
    mz::gpu::frame_loop frames = mz::gpu::frame_loop::create(gpu.value());

    // Sale solo con el aviso de cierre: el botón o el atajo del compositor, o Ctrl+C. Esc no
    // cierra el juego: va a abrir la pausa.
    window_state state;
    bool drawing = true;
    mz::core::arena input_memory{std::move(input_block).value()};
    mz::input::pending_input pending{input_memory};
    mz::input::action_map actions{mz::input::default_controls()};
    // El reloj del loop empieza aquí: lo que tardó la carga no cuenta como tiempo de juego.
    mz::core::game_loop loop{std::move(step_block).value(), std::move(frame_block).value(),
                             platform->now_ns()};
    while (true) {
        // Sin dibujar, nada frena la vuelta (con FIFO la frena el vsync): se espera el
        // próximo evento, hasta un frame.
        const std::optional<event> awaited =
            drawing ? std::nullopt : platform->wait_event(idle_frame_ms);
        // La hora del frame se lee antes que los eventos: uno que llega mientras se leen es del
        // frame siguiente.
        const std::uint64_t now_ns = platform->now_ns();
        const auto receive = [&](const event &received) {
            if (trace_input) {
                mz::game::trace_event(*platform, received);
            }
            apply(received, state);
            pending.receive(received, now_ns);
        };
        if (awaited) {
            receive(*awaited);
        }
        while (const std::optional<event> received = platform->poll_event()) {
            receive(*received);
        }
        if (state.m_quit) {
            break;
        }

        // Tamaño 0: en Windows, la ventana minimizada. Un swapchain no puede medir 0.
        const VkExtent2D size = pixels_of(*main_window);
        drawing = !state.m_minimized && size.width != 0 && size.height != 0;
        if (!drawing) {
            // Sin pasos nadie consume el input. Si se guardara, al volver caería todo junto en el
            // primero.
            static_cast<void>(actions.step(pending.take_step(now_ns)));
        }

        const auto simulate = [&](mz::core::arena &step_memory, std::uint64_t step_end_ns) {
            const mz::input::step_actions &step = actions.step(pending.take_step(step_end_ns));
            if (trace_input) {
                mz::game::trace_actions(step);
            }
            mz::game::simulate_step(world, step,
                                    {.m_meshes = meshes_to_slice,
                                     .m_pieces = pieces,
                                     .m_step_memory = step_memory,
                                     .m_scratch = scratch});
        };
        const auto render = [&](mz::core::arena &frame_memory, float alpha) {
            MZ_PLOT("alfa", alpha);
            if (!drawing) {
                return;
            }
            // En Wayland, cambiar el tamaño no hace que la presentación avise: el swapchain se
            // recrea con el evento.
            if (std::exchange(state.m_resized, false)) {
                output.recreate(size);
            }
            const std::optional<mz::gpu::frame> current = frames.begin(output);
            if (!current) {
                output.recreate(size);
                return;
            }
            ring.begin_frame(current->m_slot);
            // Las copias van fuera de begin() y end(): dentro de una pasada no se puede copiar.
            // Primero las mallas del arranque, que solo están anotadas en el primer frame.
            uploads.record(current->m_commands);
            drawn_pieces.sync(pieces, {.m_memory = gpu_memory.value(),
                                       .m_uploads = uploads,
                                       .m_ring = ring,
                                       .m_frames = frames,
                                       .m_commands = current->m_commands});
            const auto objects =
                mz::game::instances_to_draw(world, model_meshes, drawn_pieces, alpha, frame_memory);
            scene.begin(current->m_commands, background);
            meshes.record(current->m_commands, ring, orbiting_camera(now_ns), objects.span());
            scene.end(current->m_commands);
            mz::renderer::record_blit(gpu.value(), *current, scene);
            ring.end_frame();
            if (frames.end(*current, output, mz::renderer::blit_waits_image_at) ==
                mz::gpu::present_result::recreate_swapchain) {
                output.recreate(size);
            }
        };
        // Sin dibujar, el juego se detiene: nadie vería lo que pasa.
        loop.run_frame(now_ns, drawing ? mz::core::simulation::running : mz::core::simulation::held,
                       world, simulate, render);
        MZ_FRAME_MARK();
    }

    // La GPU puede estar dibujando el último frame: se la espera antes de soltar las mallas.
    frames.finish();
    drawn_pieces.destroy(gpu_memory.value());
    for (const mz::renderer::static_mesh &mesh : model_meshes) {
        mz::renderer::destroy_mesh(gpu_memory.value(), mesh);
    }
    return 0;
}
