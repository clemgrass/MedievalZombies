#pragma once

// placement: dónde queda la imagen del juego en la ventana, y cuánto se agranda.
//
// El factor es entero, el mayor que cabe: cada píxel del juego se vuelve un cuadrado de N×N, y
// todos miden lo mismo. Con un factor de 1,5, un píxel mediría 1 y el siguiente 2.
//
//   ventana de 1366×768, imagen de 640×360      factor 2: 1280×720
//
//   ┌──────────────────────────┐
//   │          24 px           │   Lo que sobra se reparte a los dos lados. Si es impar, el
//   │  ┌────────────────────┐  │   píxel de más va a la derecha o abajo.
//   │43│     1280×720       │43│
//   │  └────────────────────┘  │
//   │          24 px           │
//   └──────────────────────────┘
//
// Una ventana más chica que la imagen usa el factor 1 y muestra el centro: achicarla se
// saltaría filas y columnas. Cada eje se resuelve por separado: una ventana angosta y alta
// recorta a los lados y deja bordes arriba y abajo.

#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace mz::renderer {

struct placement {
    std::uint32_t m_factor = 1;
    // La parte de la imagen que se ve: entera, salvo en una ventana más chica.
    VkRect2D m_source{};
    // Los píxeles de la ventana que cubre: m_source, agrandado por el factor.
    VkRect2D m_target{};
};

// `image` no puede medir 0. `window` es el tamaño del swapchain, en píxeles reales.
[[nodiscard]] placement place_image(VkExtent2D image, VkExtent2D window);

// Si la imagen cubre la ventana entera, sin bordes.
[[nodiscard]] bool covers(const placement &placed, VkExtent2D window);

} // namespace mz::renderer
