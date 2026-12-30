#pragma once

// El frame más chico que se puede presentar: pintar la imagen del swapchain de un color. Los
// tests de frame_loop necesitan grabar algo, y gpu no conoce al renderer, que es quien dibuja en
// el juego.
//
// Graba, en el command buffer del frame:
//
//   barrera     la imagen pasa a poder dibujarse (COLOR_ATTACHMENT_OPTIMAL)
//   rendering   vkCmdBeginRendering con loadOp CLEAR: la GPU la pinta del color al empezar
//   barrera     la imagen pasa a poder presentarse (PRESENT_SRC_KHR)

#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"

#include <vulkan/vulkan_core.h>

// La etapa en la que el frame espera el semáforo de imagen adquirida (frame_loop::end): la
// imagen todavía puede estar en pantalla hasta que se señala. Es la etapa donde el clear
// escribe, la primera que la toca: lo que corre antes no espera a la presentación. La
// primera barrera del clear parte de esta misma etapa, y así queda encadenada a la espera.
inline constexpr VkPipelineStageFlags2 clear_waits_image_at =
    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

// `color` en lineal: el formato sRGB del swapchain lo convierte al escribir.
void record_clear(const mz::gpu::device &gpu, const mz::gpu::frame &current,
                  VkClearColorValue color);
