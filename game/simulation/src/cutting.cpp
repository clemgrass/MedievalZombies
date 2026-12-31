#include "mz/game/cutting.h"

#include "mz/core/assert.h"
#include "mz/core/cvar.h"
#include "mz/core/entity.h"
#include "mz/core/transform.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/pieces.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <variant>

namespace mz::game {

namespace {

using core::entity;
using core::previous_transform;
using core::transform;

MZ_CVAR core::cvar<float> piece_speed{
    {.m_name = "game.piece_speed",
     .m_default = 1.5F,
     .m_min = 0.0F,
     .m_max = 10.0F,
     .m_affects = core::cvar_affects::simulation,
     .m_description = "Con qué velocidad se separan los pedazos al cortar, en m/s"}};

} // namespace

std::optional<slicing::cut_error> slice(const slicing::slice_request &request, game_world &world,
                                        const step_resources &resources) {
    MZ_ZONE();
    core::entity_registry &entities = world.entities();
    const entity target = request.m_target;
    // Otro pedido del paso ya lo cortó: sigue vivo hasta que el paso termine.
    if (entities.is_marked(target)) {
        return std::nullopt;
    }

    const transform at = *world.table<transform>().get(target);
    const model from = *world.table<model>().get(target);
    const auto cut = slicing::cut_mesh(resources.m_meshes[static_cast<std::size_t>(from.m_id)],
                                       core::to_local(request.m_plane, at), resources.m_step_memory,
                                       resources.m_scratch);
    if (!cut) {
        return cut.error();
    }
    // El plano no lo tocó.
    if (cut.value().m_pieces.empty()) {
        return std::nullopt;
    }

    // Los pedazos salen de donde estaba el blanco en el paso anterior, para que el render no los
    // muestre aparecer de golpe.
    const previous_transform *const moved = world.table<previous_transform>().get(target);
    const previous_transform before = moved != nullptr ? *moved : previous_transform{.m_value = at};
    for (const slicing::piece &one : cut.value().m_pieces) {
        const entity made = entities.create();
        world.table<transform>().add(made, at);
        world.table<previous_transform>().add(made, before);
        world.table<model>().add(made, from);
        world.table<severed_piece>().add(
            made, {.m_geometry = resources.m_pieces.create(cut.value(), one)});
        // Se mueve solo el lado al que apunta la normal. El otro queda plantado: alejarlo hundiría
        // el poste en el piso.
        if (one.m_side == slicing::plane_side::positive) {
            world.table<sliding>().add(
                made, {.m_velocity = request.m_plane.normal() * piece_speed.get()});
        }
    }
    entities.destroy_later(target);
    return std::nullopt;
}

void cut_requested(std::span<const slicing::slice_request> requests, game_world &world,
                   const step_resources &resources) {
    MZ_ZONE();
    for (const slicing::slice_request &request : requests) {
        const std::optional<slicing::cut_error> failed = slice(request, world, resources);
        std::array<char, 256> buffer{};
        const std::string_view message = failed ? describe(*failed, buffer) : std::string_view{};
        if (failed) {
            // TODO(#122): al log, cuando exista.
            std::fprintf(stderr, "%.*s\n", static_cast<int>(message.size()), message.data());
        }
        MZ_ASSERT(!failed, "{}", message);
    }
}

std::string_view describe(const slicing::cut_error &error, std::span<char> buffer) {
    const auto limit = static_cast<std::ptrdiff_t>(buffer.size());
    const auto *const open = std::get_if<slicing::open_contour>(&error);
    const auto written =
        open != nullptr
            ? std::format_to_n(
                  buffer.data(), limit,
                  "No se cortó: la malla no es cerrada. El contorno se rompe en el punto {}.",
                  open->m_point)
            : std::format_to_n(buffer.data(), limit,
                               "No se cortó: un pedazo necesita {} vértices propios, y caben {}.",
                               std::get<slicing::oversized_piece>(error).m_vertices,
                               slicing::piece_max_vertices);
    return {buffer.data(), written.out};
}

} // namespace mz::game
