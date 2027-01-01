#include "mz/platform/embedded_package.h"
#include "mz/platform/pe_package.h"

#include "file_windows.h"
#include "package_section.h"
#include "windows_api.h"

#include <array>

namespace mz::platform {
namespace {

// El paquete de un ejecutable recién abierto, que se cierra si no lo lleva.
file package_of(const file &executable) {
    if (executable.m_error != file_error::none) {
        return executable;
    }
    const file package = detail::find_pe_package(executable);
    if (package.m_error != file_error::none) {
        close_file(executable);
    }
    return package;
}

} // namespace

file open_own_package() {
    std::array<wchar_t, detail::max_path_length> path{};
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    // Si la ruta no cabe, la corta y devuelve el tamaño del buffer.
    if (length == 0 || length == path.size()) {
        return detail::failed(file_error::open_failed);
    }
    return package_of(detail::open_wide(path.data()));
}

file open_embedded_package(const char *path) { return package_of(open_file(path)); }

} // namespace mz::platform
