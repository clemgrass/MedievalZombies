#include "models.h"

#include "mz/core/arena.h"
#include "mz/core/asset_format.h"
#include "mz/core/mesh_view.h"
#include "mz/core/package_format.h"
#include "mz/core/result.h"
#include "mz/platform/embedded_package.h"
#include "mz/platform/file.h"
#include "mz/resources/loader.h"

#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string_view>
#include <variant>

namespace mz::game {

namespace {

// Por qué no se pudo cargar, para completar "No se pudo cargar X: ...".
struct reason {
    std::string_view operator()(platform::file_error error) const {
        switch (error) {
        case platform::file_error::not_found:
            return "no existe. ¿Terminó de compilar?";
        case platform::file_error::package_not_found:
            return "este ejecutable no lo lleva adentro. Vuelve a descargar el juego.";
        default:
            return "no se pudo leer.";
        }
    }
    std::string_view operator()(core::package_error /*error*/) const {
        return "el paquete está roto.";
    }
    std::string_view operator()(core::asset_error error) const {
        return error == core::asset_error::bad_version
                   ? "es de otra versión del formato. Hay que volver a compilar."
                   : "el archivo está roto.";
    }
};

// El mensaje se escribe en `message`, y el error apunta ahí.
core::unexpected<std::string_view> failed(std::string_view what, std::string_view why,
                                          std::span<char> message) {
    const auto written =
        std::format_to_n(message.data(), static_cast<std::ptrdiff_t>(message.size()),
                         "No se pudo cargar {}: {}", what, why);
    return core::unexpected{std::string_view{message.data(), written.out}};
}

core::result<core::mesh_view, std::string_view> load_mesh(const resources::loader &source,
                                                          std::string_view name,
                                                          core::arena &memory,
                                                          std::span<char> message) {
    const auto asset = source.load(name, memory);
    if (!asset) {
        return failed(name, std::visit(reason{}, asset.error()), message);
    }
    const auto mesh = core::read_mesh(asset.value());
    if (!mesh) {
        return failed(name, "no es una malla, o está rota.", message);
    }
    return mesh.value();
}

} // namespace

core::result<model_views, std::string_view> load_models(core::arena &memory,
                                                        std::span<char> message) {
    // En el orden de model_id.
    constexpr std::array<std::string_view, model_count> names{"models/room.mzasset",
                                                              "models/training_post.mzasset"};
#ifdef MZ_COOKED_FOLDER
    const resources::loader source{resources::cooked_folder};
#else
    const auto package = resources::loader::open_package(platform::open_own_package(), memory);
    if (!package) {
        return failed("el paquete de recursos", std::visit(reason{}, package.error()), message);
    }
    const resources::loader &source = package.value();
#endif
    model_views loaded{};
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto mesh = load_mesh(source, names[i], memory, message);
        if (!mesh) {
            return core::unexpected{mesh.error()};
        }
        loaded[i] = mesh.value();
    }
    return loaded;
}

sliceable_meshes meshes_to_slice(const model_views &models) {
    constexpr auto post = static_cast<std::size_t>(model_id::training_post);
    sliceable_meshes meshes{};
    meshes[post] = {.m_vertices = models[post].m_vertices,
                    .m_indices = models[post].m_indices,
                    .m_weld = models[post].m_weld,
                    .m_shells = models[post].m_shells};
    return meshes;
}

} // namespace mz::game
