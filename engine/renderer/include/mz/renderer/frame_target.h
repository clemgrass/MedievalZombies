#pragma once

// frame_target: la imagen de 640×360 en la que se dibuja todo el juego, con su profundidad.
// Después, record_blit (window_blit.h) la agranda a la ventana.
//
//   const frame_target scene = frame_target::create(*gpu, *memory);
//   ...
//   scene.begin(commands, background);
//   pattern.record(commands);          // lo que se dibuja
//   scene.end(commands);
//   record_blit(*gpu, *current, scene);
//
// Las dos imágenes:
//
//   color        R8G8B8A8_SRGB  los shaders escriben en lineal, y la GPU convierte a sRGB al
//                               guardar: los 8 bits alcanzan mejor para los tonos oscuros
//   profundidad  D32_SFLOAT     empieza en 0, que en reverse-Z es lo más lejano
//
// Hay una sola para todos los frames en vuelo: solo la toca la GPU, que corre los frames en
// orden, y la primera barrera de begin() espera a que el frame anterior la haya leído. Lo que
// escribe la CPU, en cambio, sí se repite por frame (mz/gpu/frame_ring.h).
//
// Solo se mueve, nunca se copia. El allocator tiene que quedarse en su lugar y vivir más. Se
// destruye con la GPU detenida.

#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/gpu/functions.h"

#include <vulkan/vulkan_core.h>

namespace mz::renderer {

inline constexpr VkExtent2D internal_size{.width = 640, .height = 360};
inline constexpr VkFormat color_format = VK_FORMAT_R8G8B8A8_SRGB;

class frame_target {
public:
    [[nodiscard]] static frame_target create(const gpu::device &gpu, gpu::allocator &memory);

    frame_target(const frame_target &) = delete;
    frame_target &operator=(const frame_target &) = delete;
    // Mover deja el origen vacío: su destructor no destruye nada.
    frame_target(frame_target &&other) noexcept;
    frame_target &operator=(frame_target &&) = delete;
    ~frame_target();

    // Entre begin() y end() se dibuja en las dos imágenes, que empiezan limpias: el color en
    // `background`, en lineal, y la profundidad en 0.
    void begin(VkCommandBuffer commands, VkClearColorValue background) const;
    // Deja el color listo para copiarlo (TRANSFER_SRC_OPTIMAL).
    void end(VkCommandBuffer commands) const;

    [[nodiscard]] VkImage color() const { return m_color.m_handle; }

private:
    frame_target(const gpu::device &gpu, gpu::allocator &memory);

    [[nodiscard]] VkImageView view_of(VkImage image, VkFormat format,
                                      VkImageAspectFlags aspect) const;

    VkDevice m_device = VK_NULL_HANDLE;
    gpu::device_functions m_functions;
    gpu::allocator *m_memory = nullptr;
    gpu::image m_color;
    gpu::image m_depth;
    VkImageView m_color_view = VK_NULL_HANDLE;
    VkImageView m_depth_view = VK_NULL_HANDLE;
};

} // namespace mz::renderer
