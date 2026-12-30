#pragma once

#include <vulkan/vulkan_core.h>

namespace mz::gpu {

// Aborta con el nombre de la llamada si devolvió un error. Para las llamadas que solo fallan
// si el sistema se quedó sin memoria o la GPU se perdió (VK_ERROR_DEVICE_LOST): las
// enumeraciones, y las del swapchain, el frame y los pipelines, una vez verificados los
// requisitos.
void check_call(VkResult result, const char *call);

} // namespace mz::gpu
