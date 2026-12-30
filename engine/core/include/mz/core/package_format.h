#pragma once

// El formato del paquete: un solo archivo con todos los recursos cocinados, para Release. Una
// cabecera, una tabla que dice cómo se llama cada recurso y dónde está, y los recursos uno
// detrás del otro, cada uno tal como lo escribió el cocinador:
//
//   ┌────────────────┬─────────────────────────────┬───────────┬───────────┬──
//   │ package_header │ package_entry × entry_count │ recurso 0 │ recurso 1 │ …
//   └────────────────┴─────────────────────────────┴───────────┴───────────┴──
//   0                24
//
// El paquete nunca se lee entero: se lee la tabla una vez, al abrirlo, y después cada recurso
// cuando se pide. Por eso read_package valida solo la cabecera y la tabla, con el tamaño del
// paquete como dato. Que cada tramo caiga dentro del paquete se sabe sin leerlo; qué hay
// adentro lo valida quien carga el recurso (read_asset).
//
// Los recursos van sin relleno entre ellos: se copian a un búfer que sí está alineado, así que
// su posición en el paquete no importa.
//
// Un recurso se llama como su ruta relativa dentro de la carpeta de lo cocinado
// ("models/room.mzasset"). Así el mismo nombre sirve para el archivo suelto, en desarrollo, y
// para el paquete.

#include "mz/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

namespace mz::core {

// "MZPK" (MedievalZombies PacKage), en bytes sueltos como la de los assets.
inline constexpr std::array<std::byte, 4> package_signature{std::byte{'M'}, std::byte{'Z'},
                                                            std::byte{'P'}, std::byte{'K'}};
inline constexpr std::uint32_t package_format_version = 1;

// El campo del nombre, con su '\0': un nombre tiene hasta 47 bytes. Con un tamaño fijo, la
// tabla es un arreglo, y un volcado hexadecimal la muestra legible.
inline constexpr std::size_t resource_name_size = 48;

// Un límite del formato: acota cuánto se lee al abrir el paquete (package_max_table_size).
inline constexpr std::size_t package_max_entries = 256;

struct package_header {
    std::array<std::byte, 4> m_signature;
    std::uint32_t m_format_version;
    // El tamaño del paquete entero. Si no coincide, está truncado o tiene bytes de más.
    std::uint64_t m_total_size;
    std::uint64_t m_entry_count;
};

// Una entrada de la tabla. Van en orden de offset y no se pisan: cada recurso empieza donde
// termina el anterior o después (el primero, después de la tabla).
struct package_entry {
    std::array<char, resource_name_size> m_name;
    std::uint64_t m_offset; // desde el inicio del paquete
    std::uint64_t m_size;

    // El nombre sin el '\0'. Apunta a esta entrada.
    [[nodiscard]] std::string_view name() const;
};

static_assert(sizeof(package_header) == 24);
static_assert(offsetof(package_header, m_signature) == 0);
static_assert(offsetof(package_header, m_format_version) == 4);
static_assert(offsetof(package_header, m_total_size) == 8);
static_assert(offsetof(package_header, m_entry_count) == 16);
static_assert(std::is_trivially_copyable_v<package_header>);

static_assert(sizeof(package_entry) == 64);
static_assert(offsetof(package_entry, m_name) == 0);
static_assert(offsetof(package_entry, m_offset) == 48);
static_assert(offsetof(package_entry, m_size) == 56);
static_assert(std::is_trivially_copyable_v<package_entry>);

// Lo más que ocupan la cabecera y la tabla: 16 408 bytes.
inline constexpr std::size_t package_max_table_size =
    sizeof(package_header) + (package_max_entries * sizeof(package_entry));

// Por qué read_package rechazó un paquete.
enum class package_error : std::uint8_t {
    too_small,            // no cabe ni la cabecera
    bad_signature,        // no es un paquete
    bad_version,          // armado con otra versión del formato
    size_mismatch,        // m_total_size no es el tamaño del paquete
    table_out_of_bounds,  // la tabla no cabe en el paquete, o pasa de package_max_entries
    bad_name,             // un nombre vacío o sin su '\0'
    entry_out_of_bounds,  // un recurso que se sale del paquete
    entries_out_of_order, // un recurso que pisa al anterior o a la tabla
    repeated_name,        // dos recursos con el mismo nombre
};

// Si `name` puede nombrar un recurso: no está vacío, cabe en el campo y no tiene un '\0'.
[[nodiscard]] bool is_resource_name(std::string_view name);

namespace detail {
struct package_reader;
} // namespace detail

// La tabla de un paquete, ya validada. No es dueña de los bytes: apunta al búfer que recibió
// read_package. Solo la crea read_package, así que tener una es saber que todos sus recursos
// caen dentro del paquete.
class package_view {
public:
    [[nodiscard]] std::size_t entry_count() const { return m_entry_count; }

    // Pedir una entrada que no existe es un bug, y aborta en todos los builds.
    [[nodiscard]] package_entry entry(std::size_t index) const;

    // La entrada con ese nombre, si está. Recorre la tabla.
    [[nodiscard]] std::optional<package_entry> find(std::string_view name) const;

private:
    // El amigo es un struct de package_format.cpp y no read_package: declarar aquí read_package
    // nombraría result<package_view, …>, que exige que package_view ya sea un tipo completo.
    friend struct detail::package_reader;

    package_view(std::span<const std::byte> head, std::size_t entry_count)
        : m_head(head), m_entry_count(entry_count) {}

    std::span<const std::byte> m_head;
    std::size_t m_entry_count;
};

// Valida la cabecera y la tabla de un paquete que mide `package_size` bytes. `head` son sus
// primeros package_max_table_size bytes, o todos si mide menos (si tiene otro tamaño, aborta):
// se leen de una vez, sin saber todavía cuántas entradas hay, y lo que sobra se ignora.
[[nodiscard]] result<package_view, package_error> read_package(std::span<const std::byte> head,
                                                               std::uint64_t package_size);

// Un recurso para escribir.
struct package_input {
    std::string_view m_name;
    std::span<const std::byte> m_bytes;
};

// El escritor, en dos pasos como el de los assets: package_size dice cuánto mide el paquete, y
// write_package lo escribe en un búfer de ese tamaño exacto, con los recursos en el orden
// recibido.
[[nodiscard]] std::size_t package_size(std::span<const package_input> inputs);

// Aborta si `out` no mide package_size(inputs), si hay más de package_max_entries, o si un
// nombre no es válido o se repite.
void write_package(std::span<std::byte> out, std::span<const package_input> inputs);

} // namespace mz::core
