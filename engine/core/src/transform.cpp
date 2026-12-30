#include "mz/core/transform.h"

#include "mz/core/entity.h"
#include "mz/core/query.h"
#include "mz/core/zone.h"

namespace mz::core {

void save_previous(const component_table<transform> &transforms,
                   component_table<previous_transform> &previous) {
    MZ_ZONE();
    query(transforms, previous)
        .for_each([](entity, const transform &current, previous_transform &saved) {
            saved.m_value = current;
        });
}

transform interpolate(const transform &previous, const transform &current, float alpha) {
    MZ_TRACE_ONLY();
    return {.m_position = lerp(previous.m_position, current.m_position, alpha),
            .m_rotation = nlerp(previous.m_rotation, current.m_rotation, alpha)};
}

mat4 to_mat4(const transform &t) {
    mat4 result = to_mat4(t.m_rotation);
    result[3] = {t.m_position.m_x, t.m_position.m_y, t.m_position.m_z, 1.0F};
    return result;
}

} // namespace mz::core
