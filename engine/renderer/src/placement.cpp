#include "mz/renderer/placement.h"

#include "mz/core/zone.h"

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstdint>

namespace mz::renderer {
namespace {

// Un eje de la imagen y de la ventana.
struct span_1d {
    std::uint32_t m_offset = 0;
    std::uint32_t m_size = 0;
};
struct axis {
    span_1d m_source;
    span_1d m_target;
};

axis place_axis(std::uint32_t image, std::uint32_t window, std::uint32_t factor) {
    const std::uint32_t scaled = image * factor;
    if (scaled <= window) {
        return {.m_source = {.m_offset = 0, .m_size = image},
                .m_target = {.m_offset = (window - scaled) / 2, .m_size = scaled}};
    }
    // No cabe ni con el factor 1, el único que se usa sin que quepa: se ve el centro.
    return {.m_source = {.m_offset = (image - window) / 2, .m_size = window},
            .m_target = {.m_offset = 0, .m_size = window}};
}

VkRect2D rect(const span_1d &x, const span_1d &y) {
    return {.offset = {.x = static_cast<std::int32_t>(x.m_offset),
                       .y = static_cast<std::int32_t>(y.m_offset)},
            .extent = {.width = x.m_size, .height = y.m_size}};
}

} // namespace

placement place_image(VkExtent2D image, VkExtent2D window) {
    MZ_ZONE();
    const std::uint32_t fits = std::min(window.width / image.width, window.height / image.height);
    const std::uint32_t factor = std::max(fits, 1U);
    const axis x = place_axis(image.width, window.width, factor);
    const axis y = place_axis(image.height, window.height, factor);
    return {.m_factor = factor,
            .m_source = rect(x.m_source, y.m_source),
            .m_target = rect(x.m_target, y.m_target)};
}

bool covers(const placement &placed, VkExtent2D window) {
    // Basta con el tamaño: la imagen nunca se sale de la ventana, así que si mide lo mismo,
    // empieza en la esquina.
    return placed.m_target.extent.width == window.width &&
           placed.m_target.extent.height == window.height;
}

} // namespace mz::renderer
