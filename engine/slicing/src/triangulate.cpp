#include "mz/slicing/triangulate.h"

#include "mz/core/assert.h"
#include "mz/core/scalar.h"
#include "mz/core/zone.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace mz::slicing {

namespace {

// Los vecinos de un punto entre los que quedan. Cortar una oreja es unir a sus dos vecinos: no se
// mueve nada, y los números de los puntos no cambian.
struct ring_link {
    std::uint32_t m_previous;
    std::uint32_t m_next;
};

// El doble del área del triángulo, con signo: positiva si a, b, c giran en sentido antihorario.
// También dice de qué lado de la recta a → b está c: a la izquierda, positiva.
float twice_area(core::vec2 a, core::vec2 b, core::vec2 c) {
    const core::vec2 ab = b - a;
    const core::vec2 ac = c - a;
    return ab.m_x * ac.m_y - ab.m_y * ac.m_x;
}

bool same_place(core::vec2 a, core::vec2 b) {
    return core::exactly_equal(a.m_x, b.m_x) && core::exactly_equal(a.m_y, b.m_y);
}

// El polígono que va quedando mientras se le cortan las orejas.
class shrinking_polygon {
public:
    shrinking_polygon(std::span<const core::vec2> points, core::arena &memory)
        : m_points(points), m_links(memory, points.size(), "puntos sin cortar") {
        const auto count = static_cast<std::uint32_t>(points.size());
        float twice_whole = 0.0F;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t next = (i + 1) % count;
            m_links.push_back({.m_previous = (i + count - 1) % count, .m_next = next});
            // Desde el punto 0 y no desde el origen: lejos del origen, las áreas serían mucho más
            // grandes que el polígono, y su redondeo también.
            twice_whole += twice_area(points[0], points[i], points[next]);
        }
        // Un polígono sin área cuenta como antihorario: no tiene un sentido propio, y sus aristas
        // quedan cubiertas igual.
        m_turn = twice_whole < 0.0F ? -1.0F : 1.0F;
    }

    [[nodiscard]] const ring_link &around(std::uint32_t point) const { return m_links[point]; }

    void cut(std::uint32_t ear) {
        MZ_TRACE_ONLY();
        const auto [previous, next] = m_links[ear];
        m_links[previous].m_next = next;
        m_links[next].m_previous = previous;
    }

    struct choice {
        std::uint32_t m_corner;
        bool m_forced;
    };

    // La próxima esquina que se corta, entre las `count` que quedan y desde `start`.
    //
    // Primero, las que no tienen forma. Si quedaran para el final, una oreja podría taparlas: las
    // aristas de una púa caen justo sobre los lados de otro triángulo. Después, la primera oreja.
    // Y si no hay ninguna, la esquina más plana.
    [[nodiscard]] choice choose(std::uint32_t start, std::size_t count) const {
        MZ_TRACE_ONLY();
        std::uint32_t corner = start;
        for (std::size_t i = 0; i < count; ++i) {
            if (is_collapsed(corner)) {
                return {.m_corner = corner, .m_forced = true};
            }
            corner = m_links[corner].m_next;
        }
        // Después de `count` pasos, `corner` volvió a `start`.
        for (std::size_t i = 0; i < count; ++i) {
            if (is_ear(corner)) {
                return {.m_corner = corner, .m_forced = false};
            }
            corner = m_links[corner].m_next;
        }
        return {.m_corner = flattest(start, count), .m_forced = true};
    }

private:
    // Convexa, y sin otro punto en su triángulo, borde incluido. Uno sobre la diagonal nueva
    // quedaría alineado con ella, y más adelante daría un triángulo sin área.
    [[nodiscard]] bool is_ear(std::uint32_t corner) const {
        MZ_TRACE_ONLY();
        if (corner_area(corner) <= 0.0F) {
            return false;
        }
        const auto [previous, next] = m_links[corner];
        const core::vec2 a = m_points[previous];
        const core::vec2 b = m_points[corner];
        const core::vec2 c = m_points[next];
        for (std::uint32_t other = m_links[next].m_next; other != previous;
             other = m_links[other].m_next) {
            const core::vec2 p = m_points[other];
            const bool inside = m_turn * twice_area(a, b, p) >= 0.0F &&
                                m_turn * twice_area(b, c, p) >= 0.0F &&
                                m_turn * twice_area(c, a, p) >= 0.0F;
            if (inside && blocks(other, a, b, c)) {
                return false;
            }
        }
        return true;
    }

    // Dos de los tres puntos de su triángulo están en el mismo lugar: un punto repetido, o una púa
    // que va y vuelve por la misma arista. El triángulo no tiene área, y cortarlo no cambia la
    // forma de lo que queda.
    [[nodiscard]] bool is_collapsed(std::uint32_t corner) const {
        const auto [previous, next] = m_links[corner];
        const core::vec2 a = m_points[previous];
        const core::vec2 b = m_points[corner];
        const core::vec2 c = m_points[next];
        return same_place(a, b) || same_place(b, c) || same_place(c, a);
    }

    // La esquina de menor área entre las `count` que quedan, desde `start`: la que menos cambia la
    // forma de lo que falta. Si está alineada con sus vecinas, no la cambia.
    [[nodiscard]] std::uint32_t flattest(std::uint32_t start, std::size_t count) const {
        MZ_TRACE_ONLY();
        std::uint32_t best = start;
        float best_area = std::numeric_limits<float>::infinity();
        std::uint32_t corner = start;
        for (std::size_t i = 0; i < count; ++i) {
            const float area = std::fabs(corner_area(corner));
            if (area < best_area) {
                best = corner;
                best_area = area;
            }
            corner = m_links[corner].m_next;
        }
        return best;
    }

    // Si un punto que está en el triángulo a, b, c, o en su borde, impide cortar la esquina b.
    //
    // Un contorno que pasa dos veces por el mismo lugar deja un punto justo sobre una esquina:
    //
    //   - sobre a o c no molesta. Si el contorno entrara por ahí, tendría que salir cruzando el
    //     lado de enfrente, que es una arista del polígono, o terminar adentro, en un punto que ya
    //     lo impide;
    //   - sobre b, el lado de enfrente es la diagonal nueva, y nada impide cruzarla. Si el contorno
    //     entra, el triángulo taparía lo que hay entre las dos pasadas. Basta mirar una de sus dos
    //     aristas: sin cruzarse con las de b, entran las dos o ninguna.
    [[nodiscard]] bool blocks(std::uint32_t point, core::vec2 a, core::vec2 b, core::vec2 c) const {
        const core::vec2 p = m_points[point];
        if (same_place(p, b)) {
            const core::vec2 end = m_points[m_links[point].m_next];
            return m_turn * twice_area(a, b, end) > 0.0F && m_turn * twice_area(b, c, end) > 0.0F;
        }
        return !same_place(p, a) && !same_place(p, c);
    }

    // El doble del área del triángulo de una esquina: positiva si es convexa.
    [[nodiscard]] float corner_area(std::uint32_t corner) const {
        const auto [previous, next] = m_links[corner];
        return m_turn * twice_area(m_points[previous], m_points[corner], m_points[next]);
    }

    std::span<const core::vec2> m_points;
    core::fixed_vector<ring_link> m_links;
    // 1 si el polígono gira en sentido antihorario y −1 si no. Multiplicar por él las áreas deja
    // las mismas comparaciones para los dos.
    float m_turn = 1.0F;
};

} // namespace

triangulation triangulate_polygon(std::span<const core::vec2> points, core::arena &out,
                                  core::scratch_arenas &scratch) {
    MZ_ZONE();
    MZ_CHECK(points.size() >= 3, "un polígono de {} puntos no se puede triangular", points.size());

    triangulation result{.m_triangles = {out, points.size() - 2, "triángulos del polígono"},
                         .m_forced_ears = 0};
    const core::scratch_scope temp = scratch.begin(out);
    shrinking_polygon polygon{points, temp.memory()};

    std::uint32_t start = 0;
    for (std::size_t left = points.size(); left > 3; --left) {
        const auto [ear, forced] = polygon.choose(start, left);
        result.m_forced_ears += forced ? 1 : 0;
        const auto [previous, next] = polygon.around(ear);
        result.m_triangles.push_back({previous, ear, next});
        polygon.cut(ear);
        // Se salta al vecino: cortar siempre desde el mismo punto da un abanico de triángulos
        // cada vez más finos.
        start = polygon.around(next).m_next;
    }
    const auto [previous, next] = polygon.around(start);
    result.m_triangles.push_back({previous, start, next});
    return result;
}

} // namespace mz::slicing
