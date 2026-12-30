#pragma once

// La salida a la ventana: la imagen del juego se copia al swapchain, agrandada por un factor
// entero (placement.h).
//
// Graba, en el command buffer del frame:
//
//   barrera   la imagen de la ventana pasa a poder recibir copias (TRANSFER_DST_OPTIMAL)
//   clear     de negro, solo si quedan bordes. Si la imagen cubre la ventana, pintarla antes
//             sería escribirla entera dos veces
//   barrera   el clear termina antes de copiar encima (solo si lo hubo)
//   blit      vkCmdBlitImage2 con filtro nearest: cada píxel se repite, sin mezclarse con los
//             de al lado
//   barrera   la imagen pasa a poder presentarse (PRESENT_SRC_KHR)

#include "mz/gpu/device.h"
#include "mz/gpu/frame_loop.h"
#include "mz/renderer/frame_target.h"

#include <vulkan/vulkan_core.h>

namespace mz::renderer {

// Las etapas en las que el frame espera el semáforo de imagen adquirida (frame_loop::end): las
// primeras que tocan la imagen de la ventana. Lo que se dibuja antes, a 640×360, no la toca y
// corre sin esperar a que la pantalla la suelte.
inline constexpr VkPipelineStageFlags2 blit_waits_image_at =
    VK_PIPELINE_STAGE_2_CLEAR_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT;

// Después de scene.end(), en el mismo command buffer.
void record_blit(const gpu::device &gpu, const gpu::frame &current, const frame_target &scene);

} // namespace mz::renderer
