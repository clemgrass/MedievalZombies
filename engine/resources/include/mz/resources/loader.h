#pragma once

// El cargador: pide un recurso por su nombre, lo lee del disco a una arena y lo valida. Lo que
// devuelve apunta a esos bytes, sin convertir nada.
//
//   const loader source{cooked_folder}; // o loader::open_package(open_own_package(), memory)
//   const auto room = source.load("models/room.mzasset", memory);
//   if (!room) {
//       // Falta, no se pudo leer, o está roto: room.error() dice cuál.
//   }
//
// En desarrollo se cargan archivos sueltos, para no volver a enlazar el juego por cada asset que
// cambia; en Release, el paquete que va dentro del ejecutable. Un nombre vale lo mismo en los dos
// casos: es la ruta dentro de la carpeta de lo cocinado, y el nombre de la entrada en el paquete.
// Quien carga no sabe de dónde sale.
//
// Cada carga espera al disco. Se usa antes del primer frame, cuando todavía no hay nada que
// cortar.

#include "mz/core/arena.h"
#include "mz/core/asset_format.h"
#include "mz/core/package_format.h"
#include "mz/core/result.h"
#include "mz/platform/file.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <variant>

namespace mz::resources {

#ifdef MZ_COOKED_FOLDER
// La carpeta de lo cocinado de este build. En Release no existe: usarla ahí no compila.
inline constexpr std::string_view cooked_folder{MZ_COOKED_FOLDER};
#endif

// Por qué no se pudo cargar: el error de la pieza que falló, tal como lo dio. Un recurso que no
// está en el paquete es file_error::not_found, igual que un archivo suelto que falta.
using load_error = std::variant<platform::file_error, core::package_error, core::asset_error>;

class loader {
public:
    // El largo máximo de la ruta de la carpeta, en bytes.
    static constexpr std::size_t max_folder_size = 1024;

    // Carga archivos sueltos de una carpeta. `folder` tiene que vivir más que el cargador (un
    // literal, como cooked_folder). La carpeta no se revisa aquí: si falta, cada carga dará
    // file_error::not_found.
    explicit loader(std::string_view folder);

    // Carga de un paquete: el del propio ejecutable (platform::open_own_package) o un archivo
    // aparte (platform::open_file). Recibe lo que devolvieron, sin revisar: si no se pudo abrir,
    // ese es el error. Desde aquí el archivo es del cargador, que lo cierra al destruirse, o
    // enseguida si el paquete no sirve.
    //
    // Lee y valida solo la tabla, en `table_memory`: hasta core::package_max_table_size bytes, que
    // tienen que vivir más que el cargador.
    //
    // Definida aquí, con el tipo de retorno deducido: result<loader, …> en una declaración
    // exigiría que loader ya fuera un tipo completo, y dentro de su propia clase no lo es.
    [[nodiscard]] static auto open_package(const platform::file &source,
                                           core::arena &table_memory) {
        using opened = core::result<loader, load_error>;
        auto package = open(source, table_memory);
        if (!package) {
            return opened{core::unexpected{package.error()}};
        }
        return opened{loader{package.value()}};
    }

    loader(const loader &) = delete;
    loader &operator=(const loader &) = delete;
    // El cargador de origen queda sin paquete: solo se puede destruir.
    loader(loader &&other) noexcept;
    // Sin asignación por movimiento: un cargador se crea una vez, al iniciar.
    loader &operator=(loader &&) = delete;
    ~loader();

    // Lee el recurso a `memory` y lo valida. El asset apunta ahí, así que vale hasta que la
    // arena lo libere. Si algo falla, la arena queda como estaba. Que el recurso no quepa en la
    // arena no es un error de carga: aborta, como todo pedido a una arena llena.
    //
    // Un nombre que no podría estar en un paquete (core::is_resource_name) aborta también con
    // los archivos sueltos, para no descubrirlo recién en Release.
    [[nodiscard]] core::result<core::asset_view, load_error> load(std::string_view name,
                                                                  core::arena &memory) const;

private:
    struct package {
        platform::file m_file;
        core::package_view m_table;
    };
    using bytes_or_error = core::result<std::span<const std::byte>, platform::file_error>;

    explicit loader(const package &opened) : m_package(opened) {}

    static core::result<package, load_error> open(const platform::file &source,
                                                  core::arena &table_memory);

    static bytes_or_error read_loose(std::string_view folder, std::string_view name,
                                     core::arena &memory);
    static bytes_or_error read_packed(const package &source, std::string_view name,
                                      core::arena &memory);

    std::string_view m_folder;
    // Sin paquete, carga archivos sueltos de m_folder.
    std::optional<package> m_package;
};

} // namespace mz::resources
