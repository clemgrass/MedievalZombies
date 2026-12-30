#include "mz/core/fixed_timestep.h"

#include "mz/core/assert.h"
#include "mz/core/zone.h"

#include <algorithm>
#include <limits>

namespace mz::core {

std::uint32_t fixed_timestep::advance(std::uint64_t now_ns) {
    MZ_TRACE_ONLY();
    MZ_ASSERT(now_ns >= m_last_ns, "el reloj del loop retrocedió: de {} a {} ns", m_last_ns,
              now_ns);
    const std::uint64_t elapsed_ns = std::min(now_ns - m_last_ns, max_frame_ns);
    m_last_ns = now_ns;
    m_accumulated += elapsed_ns * steps_per_second;

    const std::uint64_t whole_steps = m_accumulated / step_units;
    if (whole_steps > max_steps) {
        m_accumulated = 0;
        return max_steps;
    }
    m_accumulated %= step_units;
    return static_cast<std::uint32_t>(whole_steps);
}

void fixed_timestep::hold(std::uint64_t now_ns) { m_last_ns = now_ns; }

std::uint64_t fixed_timestep::step_end_ns(std::uint32_t steps_after) const {
    MZ_TRACE_ONLY();
    MZ_ASSERT(steps_after < max_steps,
              "un frame corre hasta {} pasos, y se pidió uno con {} después", max_steps,
              steps_after);
    // El último paso termina donde empieza lo que quedó en el acumulador.
    const std::uint64_t end =
        m_last_ns * steps_per_second - m_accumulated - steps_after * step_units;
    return (end + steps_per_second - 1) / steps_per_second;
}

float fixed_timestep::alpha() const {
    MZ_TRACE_ONLY();
    // Un resto a pocos nanosegundos del paso, dividido en float, se redondea a 1.
    constexpr float just_below_one = 1.0F - std::numeric_limits<float>::epsilon() / 2.0F;
    return std::min(static_cast<float>(m_accumulated) / static_cast<float>(step_units),
                    just_below_one);
}

} // namespace mz::core
