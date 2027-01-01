#pragma once

// Por qué el cocinador rechazó un asset. Son errores del asset o del disco, no bugs del
// cocinador: mz_cook escribe el mensaje y sale con un código distinto de cero, así que el
// build falla y el juego nunca ve un asset roto.

#include <cstdint>
#include <string>
#include <string_view>

namespace mz::cooker {

enum class cook_error_kind : std::uint8_t {
    cannot_read,  // cgltf no pudo leer el archivo o alguno de sus buffers
    invalid_gltf, // cgltf_validate lo rechazó (por ejemplo, un índice fuera de los vértices)
    unsupported_extension, // pide una extensión (extensionsRequired), como Draco o meshopt
    no_mesh,               // ningún nodo tiene malla
    several_meshes,        // más de un nodo tiene malla
    has_skin,              // la malla tiene esqueleto
    not_identity,          // el objeto está movido, rotado o escalado
    no_primitives,
    not_triangles,
    no_indices,
    loose_indices, // la cantidad de índices de una primitiva no es múltiplo de 3
    missing_position,
    missing_normal,
    missing_uv,
    bad_position_type, // no es VEC3 en float
    bad_normal_type,   // no es VEC3 en float
    bad_uv_type,       // no es VEC2 en float
    // cgltf no pudo entregar los valores de un accessor: sin bufferView, sparse, o con un
    // buffer sin datos
    unreadable_accessor,
    too_many_vertices, // más de core::mesh_max_sliced_vertices
    unused_vertex,     // un vértice que ningún triángulo usa
    // Los de mz/cooker/manifold.h, que explica cada uno.
    non_finite_position,  // una posición con un NaN o un infinito
    degenerate_triangle,  // un triángulo de área cero
    non_manifold_edge,    // una arista con más de dos triángulos
    inconsistent_winding, // dos triángulos vecinos que miran hacia lados opuestos
    open_edge,            // una arista con un solo triángulo
    inverted_shell,       // una cáscara con todas sus caras hacia adentro, o sin volumen

    cannot_read_resource, // no se pudo leer un recurso que va en el paquete
    cannot_write,         // no se pudo escribir el archivo de salida
};

struct cook_error {
    cook_error_kind m_kind;
    // Dónde: el nodo de glTF (el objeto de Blender) o, si no se pudo leer un recurso o escribir la
    // salida, ese archivo. Vacío si el error es del archivo de entrada entero.
    std::string m_object;
    // Los datos de este caso que el motivo no puede decir, como cuántos vértices hay. Vacío si
    // el motivo ya lo dice todo. El {} lo hace opcional: sin él, -Wmissing-field-initializers
    // obliga a escribirlo vacío en cada error que no lo usa.
    // NOLINTNEXTLINE(readability-redundant-member-init)
    std::string m_detail{};
};

// El motivo, en una frase sin mayúscula inicial ni punto final.
[[nodiscard]] std::string_view describe(cook_error_kind kind);

// El mensaje completo: "<archivo>: <objeto>: <motivo> (<detalle>)", sin las partes vacías.
[[nodiscard]] std::string format_error(std::string_view file, const cook_error &error);

} // namespace mz::cooker
