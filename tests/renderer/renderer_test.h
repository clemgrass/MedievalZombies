#pragma once

// Los helpers de los tests del renderer: los shaders que compiló el build, los colores de un
// píxel, y una caja para dibujar.

#include "fake_loader.h"
#include "gpu_test.h"

#include "mz/core/mat.h"
#include "mz/core/mesh_format.h"
#include "mz/core/mesh_view.h"
#include "mz/core/projection.h"
#include "mz/core/vec.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/renderer/frame_target.h"
#include "mz/renderer/mesh_pass.h"
#include "mz/test/files.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

inline std::vector<std::uint32_t> compiled(std::string_view shader) {
    const std::vector<std::byte> bytes =
        mz::test::read_file(std::string{MZ_COMPILED_SHADERS} + "/" + std::string{shader} + ".spv");
    if (bytes.empty()) {
        give_up("No se pudo leer el shader compilado.");
    }
    std::vector<std::uint32_t> words(bytes.size() / sizeof(std::uint32_t));
    std::memcpy(words.data(), bytes.data(), bytes.size());
    return words;
}

inline mz::renderer::mesh_pass mesh_pass_for(const mz::gpu::device &gpu,
                                             const mz::gpu::allocator &memory) {
    return mz::renderer::mesh_pass::create(gpu, memory, compiled("mesh.vert"),
                                           compiled("mesh.frag"));
}

struct pixel {
    int m_red = 0;
    int m_green = 0;
    int m_blue = 0;
};

// De lineal a los 8 bits de sRGB, con la fórmula de la especificación.
inline int to_srgb(double linear) {
    const double encoded =
        linear <= 0.0031308 ? linear * 12.92 : (1.055 * std::pow(linear, 1.0 / 2.4)) - 0.055;
    return static_cast<int>(std::lround(encoded * 255.0));
}

// La GPU puede redondear la conversión a sRGB un paso para cada lado.
inline bool alike(const pixel &one, const pixel &other) {
    return std::abs(one.m_red - other.m_red) <= 1 && std::abs(one.m_green - other.m_green) <= 1 &&
           std::abs(one.m_blue - other.m_blue) <= 1;
}

// Los datos de una malla, dueños de su memoria.
struct test_mesh {
    std::vector<mz::core::mesh_vertex> m_vertices;
    std::vector<std::uint32_t> m_indices;

    // El renderer solo mira los vértices y los índices.
    [[nodiscard]] mz::core::mesh_view view() const {
        return {.m_vertices = m_vertices,
                .m_indices = m_indices,
                .m_submeshes = {},
                .m_weld = {},
                .m_shells = {}};
    }
};

inline constexpr std::array face_normals{
    mz::core::vec3{1.0F, 0.0F, 0.0F}, mz::core::vec3{-1.0F, 0.0F, 0.0F},
    mz::core::vec3{0.0F, 1.0F, 0.0F}, mz::core::vec3{0.0F, -1.0F, 0.0F},
    mz::core::vec3{0.0F, 0.0F, 1.0F}, mz::core::vec3{0.0F, 0.0F, -1.0F}};

// Un cubo de lado 1 centrado en el origen, con los triángulos antihorarios vistos desde afuera.
// `painted` reemplaza la normal de todas sus caras: la luz las pinta del mismo tono, y así se
// distingue un cubo de otro.
inline test_mesh cube(std::optional<mz::core::vec3> painted = std::nullopt) {
    using mz::core::vec3;
    test_mesh made;
    for (const vec3 normal : face_normals) {
        // Dos ejes de la cara, con across × along = normal: recorrer las esquinas en ese sentido
        // es ir antihorario para quien mira la cara desde afuera.
        const vec3 across{normal.m_y, normal.m_z, normal.m_x};
        const vec3 along = cross(normal, across);
        const auto first = static_cast<std::uint32_t>(made.m_vertices.size());
        for (const vec3 corner : {normal - across - along, normal + across - along,
                                  normal + across + along, normal - across + along}) {
            made.m_vertices.push_back(
                {.m_position = corner * 0.5F, .m_normal = painted.value_or(normal), .m_uv = {}});
        }
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            made.m_indices.push_back(first + corner);
        }
    }
    return made;
}

// Una cámara en `eye` que mira hacia `target`, con el formato de la imagen del juego.
inline mz::core::mat4 camera_at(mz::core::vec3 eye, mz::core::vec3 target) {
    // Mirando justo hacia arriba o hacia abajo, +Y sería paralelo a la dirección.
    const mz::core::vec3 forward = normalize(target - eye);
    const mz::core::vec3 up = std::fabs(forward.m_y) > 0.99F ? mz::core::vec3{0.0F, 0.0F, 1.0F}
                                                             : mz::core::vec3{0.0F, 1.0F, 0.0F};
    constexpr float aspect = static_cast<float>(mz::renderer::internal_size.width) /
                             static_cast<float>(mz::renderer::internal_size.height);
    return mz::core::perspective_infinite_reverse_z(std::numbers::pi_v<float> / 3.0F, aspect,
                                                    0.1F) *
           mz::core::look_at(eye, target, up);
}
