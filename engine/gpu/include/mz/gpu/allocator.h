#pragma once

// allocator: la memoria de la GPU. Pide al driver unos pocos bloques grandes al iniciar, uno por
// tiempo de vida, y reparte los recursos dentro de ellos. En el frame no se le pide memoria al
// driver.
//
//   auto memory = allocator::create(*vulkan, *gpu, bookkeeping);
//   const buffer mesh = memory->create_buffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
//   const piece cut = memory->allocate_piece(bytes, sizeof(mesh_vertex));
//   ...
//   memory->free_piece(cut);
//   memory->destroy(mesh);
//
// Los bloques:
//
//   permanente  lo que vive todo el programa: mallas e imágenes. Cada recurso es un VkBuffer o
//               un VkImage propio, ligado en su lugar del bloque
//   pedazos     la geometría que deja cada corte. Es un solo VkBuffer del tamaño del bloque, y un
//               pedazo es un tramo de él: cortar no llama al driver
//   del frame   lo que la CPU escribe en cada frame. Es un solo VkBuffer, siempre mapeado, y lo
//               reparte frame_ring
//   staging     solo si la CPU no puede escribir en los dos primeros (memory_plan.h): el origen
//               de las copias al iniciar
//
// Por qué no un vkAllocateMemory por recurso: es una llamada cara, y la especificación solo
// garantiza 4096 asignaciones vivas.
//
// Un bloque lleno aborta con su nombre y su pico, en todos los builds.
//
// Los recursos son valores simples: soltarlos es explícito. Un destructor los liberaría apenas
// el código deja de usarlos, cuando la GPU quizás todavía los lee en un frame en vuelo. Quien los
// suelta es responsable de esperar (release_queue.h). En Debug, destruir el allocator con algo sin
// soltar aborta.
//
// Para escribir los datos, uploader.h. Solo se mueve, nunca se copia. Se destruye antes que el
// dispositivo, con la GPU detenida.

#include "mz/core/arena.h"
#include "mz/core/offset_allocator.h"
#include "mz/core/result.h"
#include "mz/gpu/block_space.h"
#include "mz/gpu/device.h"
#include "mz/gpu/functions.h"
#include "mz/gpu/init_error.h"
#include "mz/gpu/instance.h"
#include "mz/gpu/memory_plan.h"

#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace mz::gpu {

// Para qué se puede usar un buffer de los bloques. El tipo de memoria se elige una vez, al
// iniciar, para un buffer con todos estos usos: la especificación garantiza que ese tipo sirve
// también para uno con menos. Al sumar un uso, sumar su etapa en la barrera de uploader.
inline constexpr VkBufferUsageFlags block_buffer_usage =
    VkBufferUsageFlags{VK_BUFFER_USAGE_VERTEX_BUFFER_BIT} | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
    VK_BUFFER_USAGE_TRANSFER_DST_BIT;

// Para qué se puede usar lo que la CPU escribe en cada frame: uniformes, arreglos que lee un
// shader, geometría que cambia siempre (la UI) y el origen de las copias.
inline constexpr VkBufferUsageFlags frame_buffer_usage =
    VkBufferUsageFlags{VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT} | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
    VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

// El formato de la profundidad del juego: el único que admiten los bloques.
inline constexpr VkFormat depth_format = VK_FORMAT_D32_SFLOAT;

struct allocator_sizes {
    std::uint32_t m_permanent = std::uint32_t{16} << 20U;
    std::uint32_t m_pieces = std::uint32_t{32} << 20U;
    std::uint32_t m_staging = std::uint32_t{8} << 20U;
    // De un frame, en el peor caso. Se reserva una vez por frame en vuelo.
    std::uint32_t m_frame = std::uint32_t{8} << 20U;
    // Cuántos recursos o pedazos puede haber a la vez.
    std::uint32_t m_max_permanent = 256;
    std::uint32_t m_max_pieces = 512;
};

// Un tramo de un VkBuffer: lo que se liga para dibujar, y a donde escribe uploader.
struct buffer_range {
    VkBuffer m_handle = VK_NULL_HANDLE;
    VkDeviceSize m_offset = 0;
    VkDeviceSize m_size = 0;
    // El comienzo del tramo, si la CPU puede escribir en él; si no, nullptr. Solo para escribir,
    // y en orden: leer de esta memoria puede ser muy lento.
    std::byte *m_mapped = nullptr;
};

// Un buffer del bloque permanente.
struct buffer {
    buffer_range m_range;
    core::allocation m_place;
};

// Un tramo del bloque de los pedazos.
struct piece {
    buffer_range m_range;
    core::allocation m_place;
};

// Una imagen del bloque permanente. Nace en VK_IMAGE_LAYOUT_UNDEFINED.
struct image {
    VkImage m_handle = VK_NULL_HANDLE;
    core::allocation m_place;
};

struct image_info {
    // De color, o depth_format.
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    VkExtent2D m_extent{};
    VkImageUsageFlags m_usage = 0;
};

class allocator {
public:
    // Lo que ocupan en la CPU los datos del reparto con los tamaños por defecto, con margen.
    static constexpr std::size_t bookkeeping_size = std::size_t{128} << 10U;

    // Reserva los bloques y los toca enteros. `bookkeeping` guarda los datos del reparto, y tiene
    // que vivir más que el allocator. Falla si ningún tipo de memoria sirve para todo, o si el
    // driver no tiene la memoria: depende de la máquina de quien juega.
    //
    // Definida aquí, con el tipo de retorno deducido, por lo mismo que instance::create.
    [[nodiscard]] static auto create(const instance &owner, const device &gpu,
                                     core::arena &bookkeeping, const allocator_sizes &sizes = {},
                                     route_request request = route_request::automatic) {
        using created = core::result<allocator, init_error>;
        allocator made{owner, gpu, bookkeeping, sizes};
        if (const std::optional<init_error> failed = made.build(owner, gpu, sizes, request)) {
            return created{core::unexpected{*failed}};
        }
        return created{std::move(made)};
    }

    allocator(const allocator &) = delete;
    allocator &operator=(const allocator &) = delete;
    // Mover deja el origen vacío: su destructor no destruye nada.
    allocator(allocator &&other) noexcept;
    allocator &operator=(allocator &&) = delete;
    ~allocator();

    // Un buffer del bloque permanente. `usage` es parte de block_buffer_usage; recibir copias se
    // suma solo, porque olvidarlo se notaría recién en una GPU que usa staging.
    [[nodiscard]] buffer create_buffer(VkDeviceSize size, VkBufferUsageFlags usage);
    [[nodiscard]] image create_image(const image_info &info);
    // La GPU ya no puede estar usándolos.
    void destroy(const buffer &old);
    void destroy(const image &old);

    // `size` bytes del bloque de los pedazos, desde un múltiplo de `alignment`: el tamaño de un
    // vértice, si se dibuja con vertexOffset. No llama a Vulkan.
    [[nodiscard]] piece allocate_piece(VkDeviceSize size, VkDeviceSize alignment);
    // La GPU ya no puede estar usándolo.
    void free_piece(const piece &old) { m_pieces.free(old.m_place); }

    // El buffer de staging entero, para uploader. Vacío si la CPU escribe directo en los bloques.
    [[nodiscard]] const buffer_range &staging() const { return m_staging; }

    // El bloque del frame entero, para frame_ring, y la alineación con que se reparte: la que la
    // GPU exige para ligar un uniforme o un arreglo de un shader.
    [[nodiscard]] const buffer_range &frame_memory() const { return m_frame; }
    [[nodiscard]] VkDeviceSize frame_alignment() const { return m_frame_alignment; }

    [[nodiscard]] upload_route route() const { return m_plan.m_route; }
    // El uso y el pico de cada bloque.
    [[nodiscard]] const block_space &permanent() const { return m_permanent; }
    [[nodiscard]] const block_space &pieces() const { return m_pieces; }

private:
    allocator(const instance &owner, const device &gpu, core::arena &bookkeeping,
              const allocator_sizes &sizes);

    // Un VkDeviceMemory y, si la CPU lo ve, su comienzo.
    struct block {
        VkDeviceMemory m_memory = VK_NULL_HANDLE;
        std::byte *m_mapped = nullptr;
    };

    // Crea todo en orden. Si algo falla, devuelve el error y deja creado lo de antes: el
    // destructor lo limpia.
    std::optional<init_error> build(const instance &owner, const device &gpu,
                                    const allocator_sizes &sizes, route_request request);
    // Vacío si se pudo.
    std::optional<init_error> reserve(block &reserved, VkDeviceSize size, std::uint32_t type,
                                      bool is_mapped);
    // Un buffer del tamaño del bloque, ligado a su comienzo. mapped_range() da además el tramo
    // entero, para los bloques que la CPU siempre ve.
    [[nodiscard]] buffer_range mapped_range(const block &target, VkDeviceSize size,
                                            VkBufferUsageFlags usage) const;
    [[nodiscard]] VkBuffer whole_buffer(const block &target, VkDeviceSize size,
                                        VkBufferUsageFlags usage) const;
    // Llena con ceros los bloques que la CPU no ve, con un envío a la GPU, y espera.
    void touch_on_gpu(const device &gpu, const allocator_sizes &sizes) const;

    VkDevice m_device = VK_NULL_HANDLE;
    device_functions m_functions;
    memory_plan m_plan;

    block m_permanent_block;
    block m_pieces_block;
    block m_frame_block;
    block m_staging_block;
    VkBuffer m_pieces_buffer = VK_NULL_HANDLE;
    buffer_range m_frame;
    VkDeviceSize m_frame_alignment;
    buffer_range m_staging;

    block_space m_permanent;
    block_space m_pieces;
};

} // namespace mz::gpu
