#pragma once

// El juego sin ventana ni GPU: el mismo camino que main.cpp, desde los eventos del teclado hasta el
// estado de la simulación.
//
//   headless_game game{{pressed(key::c, 100 * ms), released(key::c, 150 * ms)}};
//   game.run_steps(60);
//   game.world().table<severed_piece>().size();

#include "mz/core/arena.h"
#include "mz/core/assert.h"
#include "mz/core/asset_format.h"
#include "mz/core/game_loop.h"
#include "mz/core/mesh_format.h"
#include "mz/core/region.h"
#include "mz/core/scratch.h"
#include "mz/core/state_hash.h"
#include "mz/game/game_world.h"
#include "mz/game/simulation.h"
#include "mz/input/action_map.h"
#include "mz/input/controls.h"
#include "mz/input/pending_input.h"
#include "mz/platform/event.h"
#include "mz/platform/key.h"
#include "mz/slicing/mesh.h"
#include "mz/slicing/piece_store.h"
#include "mz/test/assets.h"
#include "mz/test/files.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mz::test {

inline constexpr std::uint64_t ms = 1'000'000;
inline constexpr std::size_t kib = std::size_t{1} << 10U;
inline constexpr std::uint64_t second_ns = 1'000'000'000;

inline core::region make_region(std::string_view name, std::size_t bytes) {
    auto created = core::region::create(name, bytes);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región \"{}\"", name);
    return std::move(created).value();
}

inline platform::event key_event(platform::event_type type, platform::key which,
                                 std::uint64_t at_ns) {
    platform::event made;
    made.m_timestamp_ns = at_ns;
    made.m_type = type;
    made.m_key = which;
    return made;
}
inline platform::event pressed(platform::key which, std::uint64_t at_ns) {
    return key_event(platform::event_type::key_down, which, at_ns);
}
inline platform::event released(platform::key which, std::uint64_t at_ns) {
    return key_event(platform::event_type::key_up, which, at_ns);
}

// El poste de M3, tal como lo lee el juego.
struct cooked_post {
    cooked_post() {
        const std::vector<std::byte> bytes =
            read_file(std::string{MZ_COOKED_MODELS} + "/training_post.mzasset");
        const auto asset = core::read_asset(bytes);
        if (!asset.has_value()) {
            ADD_FAILURE() << "el build no cocinó el poste";
            return;
        }
        m_vertices =
            section_as<core::mesh_vertex>(asset.value(), core::section_kind::mesh_vertices);
        m_indices = section_as<std::uint32_t>(asset.value(), core::section_kind::mesh_indices);
        m_weld = section_as<std::uint32_t>(asset.value(), core::section_kind::mesh_weld);
        m_shells = section_as<std::uint32_t>(asset.value(), core::section_kind::mesh_shells);
    }

    [[nodiscard]] slicing::sliceable_mesh view() const {
        return {.m_vertices = m_vertices,
                .m_indices = m_indices,
                .m_weld = m_weld,
                .m_shells = m_shells};
    }

    std::vector<core::mesh_vertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    std::vector<std::uint32_t> m_weld;
    std::vector<std::uint32_t> m_shells;
};

class headless_game {
public:
    explicit headless_game(std::vector<platform::event> trace = {}) : m_trace(std::move(trace)) {
        m_meshes[static_cast<std::size_t>(game::model_id::training_post)] = m_post.view();
        m_hashes.reserve(4096);
        game::create_scene(m_world);
    }

    // Un frame que termina en `now_ns`: llegan los eventos de la traza, y corren los pasos que
    // toquen.
    void frame(std::uint64_t now_ns) {
        while (m_next < m_trace.size() && m_trace[m_next].m_timestamp_ns <= now_ns) {
            m_pending.receive(m_trace[m_next], now_ns);
            ++m_next;
        }
        m_loop.run_frame(
            now_ns, core::simulation::running, m_world,
            [&](core::arena &step_memory, std::uint64_t step_end_ns) {
                // Al empezar un paso, el estado es el que dejó el anterior, ya sin lo destruido.
                m_hashes.push_back(core::state_hash(m_world));
                game::simulate_step(m_world, m_actions.step(m_pending.take_step(step_end_ns)),
                                    {.m_meshes = m_meshes,
                                     .m_pieces = m_store,
                                     .m_step_memory = step_memory,
                                     .m_scratch = m_scratch});
            },
            [](core::arena &, float) {});
    }

    // `count` pasos más, uno por frame.
    void run_steps(std::uint64_t count) {
        for (std::uint64_t i = 0; i < count; ++i) {
            ++m_steps;
            // Hacia arriba: el frame alcanza justo para que el paso termine.
            frame((m_steps * second_ns + 59) / 60);
        }
    }

    [[nodiscard]] game::game_world &world() { return m_world; }
    [[nodiscard]] const slicing::piece_store &pieces() const { return m_store; }
    // El hash del estado antes de cada paso.
    [[nodiscard]] const std::vector<std::uint64_t> &hashes() const { return m_hashes; }

private:
    cooked_post m_post;
    game::sliceable_meshes m_meshes{};
    std::vector<platform::event> m_trace;
    std::size_t m_next = 0;
    std::uint64_t m_steps = 0;
    std::vector<std::uint64_t> m_hashes;

    core::arena m_permanent{make_region("permanente", 1024 * kib)};
    core::scratch_arenas m_scratch{make_region("scratch 1", 1024 * kib),
                                   make_region("scratch 2", 1024 * kib)};
    game::game_world m_world{m_permanent, 64};
    slicing::piece_store m_store{m_permanent, std::uint32_t{256} << 10U, 16};
    input::pending_input m_pending{m_permanent};
    input::action_map m_actions{input::default_controls()};
    core::game_loop m_loop{make_region("paso", 1024 * kib), make_region("frame", 64 * kib), 0};
};

} // namespace mz::test
