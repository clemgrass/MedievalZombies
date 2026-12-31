#include "models.h"

#include "mz/core/arena.h"
#include "mz/core/asset_format.h"
#include "mz/core/mesh_view.h"
#include "mz/core/package_format.h"
#include "mz/core/result.h"
#include "mz/platform/file.h"
#include "mz/resources/loader.h"

#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string_view>
#include <variant>

namespace mz::game {

#ifdef MZ_COOKED_FOLDER
namespace {

// Por qué no se pudo cargar, para completar "No se pudo cargar X: ...".
struct reason {
    std::string_view operator()(platform::file_error error) const {
        return error == platform::file_error::not_found ? "no existe. ¿Terminó de compilar?"
                                                        : "no se pudo leer.";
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

core::result<core::mesh_view, std::string_view> load_mesh(const resources::loader &source,
                                                          std::string_view name,
                                                          core::arena &memory,
                                                          std::span<char> message) {
    const auto failed = [&](std::string_view why) {
        const auto written =
            std::format_to_n(message.data(), static_cast<std::ptrdiff_t>(message.size()),
                             "No se pudo cargar {}: {}", name, why);
        return core::unexpected{std::string_view{message.data(), written.out}};
    };
    const auto asset = source.load(name, memory);
    if (!asset) {
        return failed(std::visit(reason{}, asset.error()));
    }
    const auto mesh = core::read_mesh(asset.value());
    if (!mesh) {
        return failed("no es una malla, o está rota.");
    }
    return mesh.value();
}

} // namespace

core::result<model_views, std::string_view> load_models(core::arena &memory,
                                                        std::span<char> message) {
    // En el orden de model_id.
    constexpr std::array<std::string_view, model_count> names{"models/room.mzasset",
                                                              "models/training_post.mzasset"};
    const resources::loader source{resources::cooked_folder};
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
#else
// TODO(#134): leerlos del paquete que va a llevar el ejecutable. Hasta entonces, un build de
// Release no tiene de dónde: no puede llevar una ruta de la máquina donde se compiló.
core::result<model_views, std::string_view> load_models(core::arena & /*memory*/,
                                                        std::span<char> /*message*/) {
    return core::unexpected{
        std::string_view{"Este ejecutable es de Release y todavía no lleva los modelos adentro. "
                         "Usa el de debug o el de relwithdebinfo."}};
}
#endif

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
