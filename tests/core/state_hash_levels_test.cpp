// Una simulación chica cuyo hash final es siempre el mismo número, con Clang y con GCC, de -O0 a
// -O3. tests/core/CMakeLists.txt compila este archivo cuatro veces, una por nivel.
//
// Son cuatro ejecutables y no cuatro copias en uno: las funciones inline y las plantillas se
// llaman igual en todas las copias, y el enlazador se queda con una sola. Se estaría probando
// cuatro veces el mismo nivel.

#include "mz/core/arena.h"
#include "mz/core/entity.h"
#include "mz/core/quat.h"
#include "mz/core/region.h"
#include "mz/core/state_hash.h"
#include "mz/core/state_hasher.h"
#include "mz/core/vec.h"
#include "mz/core/world.h"
#include "mz/core/zone.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace {

using mz::core::arena;
using mz::core::entity;
using mz::core::quat;
using mz::core::region;
using mz::core::state_hasher;
using mz::core::vec3;

// Tiene un hueco de 3 bytes después de m_kind.
struct body {
    static constexpr std::string_view name = "cuerpo";
    std::uint8_t m_kind = 0;
    vec3 m_position;
    vec3 m_velocity;
    quat m_rotation;
    std::uint32_t m_age = 0;
};
void hash_fields(state_hasher &h, const body &b) {
    MZ_TRACE_ONLY();
    const auto &[kind, position, velocity, rotation, age] = b;
    h.mix(kind);
    h.mix(position);
    h.mix(velocity);
    h.mix(rotation);
    h.mix(age);
}

using body_world = mz::core::world<body>;

constexpr std::uint32_t most_bodies = 64;

void spawn(body_world &w, std::uint32_t number) {
    const auto n = static_cast<float>(number % 17U);
    w.table<body>().add(w.entities().create(), {.m_kind = static_cast<std::uint8_t>(number),
                                                .m_position = {n * 0.3F, 2.0F, n * -0.7F},
                                                .m_velocity = {1.0F, n * 0.1F, 0.3F},
                                                .m_rotation = {},
                                                .m_age = 0});
}

// Solo sumas, productos, divisiones y raíces: IEEE 754 fija su resultado bit a bit. sin, cos y
// las demás dependen de la glibc, y con ellas el hash guardado también.
void move(body &b) {
    constexpr float dt = 1.0F / 60.0F;
    const vec3 to_center = vec3{0.0F, 1.0F, 0.0F} - b.m_position;
    b.m_velocity = b.m_velocity + to_center * (dt * 9.0F / (1.0F + length(to_center)));
    b.m_velocity.m_y -= 3.0F * dt;
    b.m_position = b.m_position + b.m_velocity * dt;
    if (b.m_position.m_y < 0.0F) {
        b.m_position.m_y = -b.m_position.m_y;
        b.m_velocity.m_y *= -0.8F;
    }
    const vec3 half_turn = b.m_velocity * (dt * 0.5F);
    b.m_rotation =
        normalize(b.m_rotation * quat{half_turn.m_x, half_turn.m_y, half_turn.m_z, 1.0F});
    ++b.m_age;
}

std::uint64_t run_simulation() {
    auto created = region::create("simulación", std::size_t{32} << 10U);
    MZ_CHECK(created.has_value(), "el test no pudo crear la región");
    arena memory{std::move(created).value()};
    body_world w{memory, most_bodies};
    for (std::uint32_t step = 0; step < 600; ++step) {
        if (w.entities().size() < most_bodies) {
            spawn(w, step);
        }
        w.table<body>().for_each([&](entity e, body &b) {
            move(b);
            // Cada una dura distinto, para que los índices se reusen en desorden.
            if (b.m_age > 40U + (e.index() * 7U) % 50U) {
                w.entities().destroy_later(e);
            }
        });
        w.destroy_marked();
    }
    return mz::core::state_hash(w);
}

// El hash guardado. Si cambias la simulación de este archivo o qué mezcla state_hash(), cambia:
// el número nuevo es el que imprime la falla, y tiene que ser el mismo en los cuatro niveles y en
// los dos compiladores. Si no tocaste nada de eso, es un bug.
TEST(StateHashLevelsTest, TheSimulationEndsInTheStoredHash) {
    const std::uint64_t hash = run_simulation();
    EXPECT_EQ(hash, run_simulation());
    EXPECT_EQ(hash, 18'211'869'374'602'877'881U);
}

} // namespace
