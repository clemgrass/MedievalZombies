#pragma once

// El quinto paso del corte: la tapa, la cara nueva que cierra cada lado.
//
// Cada contorno se lleva a 2D, se triangula una sola vez y da dos tapas, una por lado, con los
// mismos triángulos girados al revés. Usan los mismos puntos de corte que la piel, en el mismo
// lugar, bit a bit: por eso no queda una grieta entre las dos.

#include "mz/core/arena.h"
#include "mz/core/fixed_vector.h"
#include "mz/core/mesh_format.h"
#include "mz/core/plane.h"
#include "mz/core/scratch.h"
#include "mz/core/vec.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/section.h"

#include <array>
#include <cstdint>

namespace mz::slicing {

// Dos ejes sobre el plano, de largo 1 y perpendiculares, con u × v = normal (mano derecha). Con
// ese orden, un giro antihorario en 2D es antihorario visto desde donde apunta la normal, y tiene
// área positiva. Con u × v = −normal, los contornos exteriores se confundirían con agujeros.
struct plane_basis {
    core::vec3 m_u;
    core::vec3 m_v;

    // Un punto del plano en esta base, en metros.
    [[nodiscard]] core::vec2 project(core::vec3 point) const {
        return {dot(point, m_u), dot(point, m_v)};
    }
};

// Cualquier par de ejes sirve; este solo depende de la normal, así que el mismo corte da siempre
// la misma tapa.
[[nodiscard]] plane_basis make_plane_basis(core::vec3 normal);

struct cap_triangle {
    // Vértices de section_caps::m_vertices.
    std::array<std::uint32_t, 3> m_indices;
    // El contorno que tapa: de él sale la cáscara.
    std::uint32_t m_contour;
    plane_side m_side;
};

struct section_caps {
    // Dos por punto de corte, uno por lado, porque cada tapa tiene su normal. Con n puntos, el
    // punto p es el vértice p en la tapa del lado positivo y el n + p en la del negativo. La UV es
    // el punto en la base del plano, en metros, y es la misma en los dos.
    core::fixed_vector<core::mesh_vertex> m_vertices;
    // De a pares: el del lado positivo y, enseguida, el mismo del lado negativo. Un contorno
    // detrás del otro.
    core::fixed_vector<cap_triangle> m_triangles;
    // Las orejas forzadas de todos los contornos (mz/slicing/triangulate.h). No es un error: es
    // normal si el plano pasa por un vértice de la malla.
    std::uint32_t m_forced_ears = 0;
};

// Las tapas de los dos lados, en `out`. `cut` es el plano con que se encontró la sección. La
// normal de cada tapa apunta hacia afuera de su pedazo: la del lado positivo, contra la del plano.
//
// Cada contorno se tapa solo, sin mirar si está dentro de otro. Un contorno invertido, que gira en
// sentido horario visto desde la normal, da triángulos que miran hacia adentro: el pedazo queda
// cerrado igual.
[[nodiscard]] section_caps cap_contours(const core::plane &cut, const mesh_section &section,
                                        const section_contours &contours, core::arena &out,
                                        core::scratch_arenas &scratch);

} // namespace mz::slicing
