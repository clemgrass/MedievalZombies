#pragma once

// frame_ring: la memoria de lo que la CPU escribe en cada frame y la GPU lee una sola vez: las
// matrices, los uniformes, y el origen de las copias en la ruta de staging. Es un anillo de
// slots, uno por frame en vuelo.
//
//   frame_ring ring{memory.frame_memory(), memory.frame_alignment()};
//   ...
//   std::optional<frame> current = frames.begin(output);   // la GPU ya soltó este slot
//   ring.begin_frame(current->m_slot);
//   const buffer_range camera = ring.allocate(sizeof(camera_data));
//   std::memcpy(camera.m_mapped, &data, sizeof(camera_data));
//   ...
//   ring.end_frame();
//   frames.end(*current, output, etapa);
//
//   [ slot 0            ][ slot 1            ]
//     la CPU lo escribe    la GPU lo lee         frame 3
//     la GPU lo lee        la CPU lo escribe     frame 4
//
// Por qué un slot por frame: la GPU lee los datos después de que la CPU los escribió, mientras la
// CPU ya prepara el frame siguiente. Con uno solo, el frame nuevo cambiaría las matrices del que
// se está dibujando. Por eso su tamaño es el peor caso de un frame, por los frames en vuelo.
//
// Se escribe solo entre begin_frame() y end_frame(): antes, la GPU quizás todavía lee el slot, y
// después, ya lo está leyendo. Lo que se pidió vale hasta el próximo begin_frame() del slot.
//
// El slot lleno aborta con su pico, en todos los builds: su tamaño es un contrato. No llama a
// Vulkan, y no es dueño de la memoria.

#include "mz/gpu/allocator.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace mz::gpu {

class frame_ring {
public:
    // `memory` se parte en un slot por frame en vuelo. `alignment` es la mínima de todo lo que se
    // pida: la que exige la GPU para ligar un uniforme. Es una potencia de 2, y el slot, un
    // múltiplo de ella.
    frame_ring(const buffer_range &memory, VkDeviceSize alignment);

    // Vacía el slot de este frame (frame::m_slot). Va después de frame_loop::begin(), que esperó
    // a que la GPU terminara con él.
    void begin_frame(std::uint32_t slot);
    // Va antes de frame_loop::end(), que entrega el slot a la GPU.
    void end_frame();

    // `size` bytes del slot. La alineación de la GPU se aplica siempre, porque olvidarla solo se
    // notaría en una GPU que pide más que la de desarrollo; `alignment` sirve para pedir más.
    [[nodiscard]] buffer_range allocate(VkDeviceSize size, VkDeviceSize alignment = 1);

    // Lo que cabe en un frame, lo que lleva ocupado este, y lo más que ocupó uno.
    [[nodiscard]] VkDeviceSize capacity() const { return m_slot_size; }
    [[nodiscard]] VkDeviceSize used() const { return m_used; }
    [[nodiscard]] VkDeviceSize peak() const { return m_peak; }

private:
    buffer_range m_memory;
    VkDeviceSize m_alignment;
    VkDeviceSize m_slot_size;
    // Dónde empieza en el VkBuffer el slot de este frame.
    VkDeviceSize m_slot_start = 0;
    VkDeviceSize m_used = 0;
    VkDeviceSize m_peak = 0;
    bool m_is_open = false;
};

} // namespace mz::gpu
