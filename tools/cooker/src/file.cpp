#include "mz/cooker/file.h"

#include <cstdio>
#include <filesystem>
#include <system_error>

namespace mz::cooker {

core::result<std::monostate, cook_error> write_file_atomic(const std::string &path,
                                                           std::span<const std::byte> bytes) {
    const std::string temporary = path + ".tmp";
    const cook_error failed{.m_kind = cook_error_kind::cannot_write, .m_object = path};

    std::FILE *file = std::fopen(temporary.c_str(), "wb");
    if (file == nullptr) {
        return core::unexpected{failed};
    }
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    // fwrite puede dejar los bytes en el búfer de stdio: un disco lleno se nota recién al
    // vaciarlo, en fclose.
    const bool closed = std::fclose(file) == 0;
    // La de <filesystem> y no std::rename: esa, en Windows, falla si la salida ya existe.
    std::error_code rename_error;
    if (written && closed) {
        std::filesystem::rename(temporary, path, rename_error);
    }
    if (!written || !closed || rename_error) {
        // Si tampoco se puede borrar, queda un .tmp, que nadie lee: el error ya es el de
        // escritura.
        static_cast<void>(std::remove(temporary.c_str()));
        return core::unexpected{failed};
    }
    return std::monostate{};
}

} // namespace mz::cooker
