#pragma once

// mesh_pass: dibuja mallas estáticas, enteras o cortadas, en un frame_target, con profundidad.
//
//   const mesh_pass meshes = mesh_pass::create(*gpu, *memory, vertex_spirv, fragment_spirv);
//   ...
//   const std::array objects{mesh_instance{.m_mesh = &room, .m_transform = {}}};
//   scene.begin(commands, background);
//   meshes.record(commands, ring, projection * view, objects);
//   scene.end(commands);
//
// Cómo sabe cada llamada qué dibuja:
//
//   anillo del frame   [ cámara ][ objeto 0 │ objeto 1 │ … ]
//                         ↑         ↑
//   descriptor set        binding 0 y binding 1, cada uno con el offset de este frame
//   push constant         el número del objeto, 4 bytes por llamada
//
// Hay un solo descriptor set para todos los frames: apunta al anillo entero, y lo que cambia es
// el offset que se le pasa al ligarlo (los *_DYNAMIC de Vulkan). Con uno por frame en vuelo
// habría que reescribirlo o tener varios, para decir lo mismo.
//
// Solo se mueve, nunca se copia. Se destruye antes que el dispositivo, con la GPU detenida.

#include "mz/core/mat.h"
#include "mz/gpu/allocator.h"
#include "mz/gpu/device.h"
#include "mz/gpu/frame_ring.h"
#include "mz/gpu/functions.h"
#include "mz/renderer/piece_mesh.h"
#include "mz/renderer/static_mesh.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>

namespace mz::renderer {

// Un objeto en el mundo. Varios pueden usar la misma malla.
struct mesh_instance {
    const static_mesh *m_mesh = nullptr;
    // Si está, se dibuja solo este pedazo de m_mesh, con dos llamadas, y no la malla entera.
    const piece_mesh *m_piece = nullptr;
    // Del espacio de la malla al mundo: rota, traslada y escala parejo.
    core::mat4 m_transform;
};

class mesh_pass {
public:
    // Cuántos objetos caben en un frame. El anillo guarda lugar para todos aunque haya menos,
    // porque el tramo que ve el shader tiene un tamaño fijo.
    static constexpr std::uint32_t max_objects = 256;

    // `vertex` es shaders/mesh.vert, y `fragment`, shaders/mesh.frag, en SPIR-V. El anillo que
    // reciba record() tiene que repartir la memoria del frame de `memory`.
    [[nodiscard]] static mesh_pass create(const gpu::device &gpu, const gpu::allocator &memory,
                                          std::span<const std::uint32_t> vertex,
                                          std::span<const std::uint32_t> fragment);

    mesh_pass(const mesh_pass &) = delete;
    mesh_pass &operator=(const mesh_pass &) = delete;
    // Mover deja el origen vacío: su destructor no destruye nada.
    mesh_pass(mesh_pass &&other) noexcept;
    mesh_pass &operator=(mesh_pass &&) = delete;
    ~mesh_pass();

    // Entre begin() y end() de un frame_target, y con `ring` abierto. Más de max_objects aborta,
    // en todos los builds.
    void record(VkCommandBuffer commands, gpu::frame_ring &ring, const core::mat4 &view_projection,
                std::span<const mesh_instance> objects) const;

private:
    explicit mesh_pass(const gpu::device &gpu);

    void create_descriptors(VkBuffer frame_memory);

    VkDevice m_device = VK_NULL_HANDLE;
    gpu::device_functions m_functions;
    VkDescriptorSetLayout m_set_layout = VK_NULL_HANDLE;
    // El pool es el dueño del set: destruirlo lo libera.
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
};

} // namespace mz::renderer
