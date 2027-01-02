#include "file_windows.h"

#include "windows_api.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace mz::platform {
namespace {

// Un HANDLE es un número guardado en un void *, no una dirección: el file, que es el mismo en los
// dos sistemas, lo lleva como entero.
// NOLINTNEXTLINE(performance-no-int-to-ptr)
HANDLE handle_of(const file &source) { return reinterpret_cast<HANDLE>(source.m_handle); }

[[noreturn]] void fail_to_close(unsigned long error) {
    std::fprintf(stderr, "platform::close_file: CloseHandle falló (error %lu)\n", error);
    std::abort();
}

} // namespace

file detail::open_wide(const wchar_t *path) {
    // FILE_SHARE_*: mientras está abierto, otro programa lo puede escribir, borrar o renombrar,
    // como en Linux. Sin eso, Windows se lo impediría.
    // FILE_FLAG_BACKUP_SEMANTICS: deja abrir también una carpeta. Sin la bandera, una carpeta da
    // el mismo error que un archivo sin permiso, y no se podrían distinguir.
    HANDLE opened =
        CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (opened == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        const bool missing = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
        return {.m_error = missing ? file_error::not_found : file_error::open_failed};
    }
    // Falla con lo que no es un archivo de disco, como NUL o una tubería.
    BY_HANDLE_FILE_INFORMATION info{};
    const bool on_disk = GetFileInformationByHandle(opened, &info) != 0;
    const file source{.m_handle = reinterpret_cast<std::intptr_t>(opened),
                      .m_size = (std::uint64_t{info.nFileSizeHigh} << 32U) | info.nFileSizeLow};
    if (!on_disk || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        close_file(source);
        return {.m_error = file_error::not_a_file};
    }
    return source;
}

file open_file(const char *path) {
    // El engine escribe las rutas en UTF-8, y las funciones de Windows que aceptan cualquier
    // nombre (las que terminan en W) las piden en UTF-16. Falla si la ruta no es UTF-8 válido o
    // no cabe.
    std::array<wchar_t, detail::max_path_length> wide{};
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide.data(),
                            static_cast<int>(wide.size())) == 0) {
        return {.m_error = file_error::open_failed};
    }
    return detail::open_wide(wide.data());
}

file_error read_file_at(const file &source, std::uint64_t offset, std::span<std::byte> out) {
    // Con una resta y no con offset + size, que puede pasar de 2^64 y dar la vuelta.
    if (offset > source.m_size || out.size() > source.m_size - offset) {
        return file_error::end_of_file;
    }
    offset += source.m_start;
    while (!out.empty()) {
        // El offset va en el OVERLAPPED, que es la forma de Windows de hacer un pread. El archivo
        // no se abrió como asíncrono, así que ReadFile igual espera a que termine.
        OVERLAPPED position{};
        position.Offset = static_cast<DWORD>(offset & 0xFFFFFFFFU);
        position.OffsetHigh = static_cast<DWORD>(offset >> 32U);
        // ReadFile cuenta en 32 bits: un tramo más largo se lee de a 1 GiB.
        constexpr std::size_t max_read = std::size_t{1} << 30U;
        const auto wanted = static_cast<DWORD>(std::min(out.size(), max_read));
        DWORD count = 0;
        if (ReadFile(handle_of(source), out.data(), wanted, &count, &position) == 0) {
            return GetLastError() == ERROR_HANDLE_EOF ? file_error::end_of_file
                                                      : file_error::read_failed;
        }
        if (count == 0) {
            return file_error::end_of_file;
        }
        out = out.subspan(count);
        offset += count;
    }
    return file_error::none;
}

void close_file(const file &source) {
    // El -1 de un archivo sin abrir se revisa aparte: para Windows también es "este proceso"
    // (GetCurrentProcess), y CloseHandle lo acepta sin hacer nada.
    if (handle_of(source) == INVALID_HANDLE_VALUE) {
        fail_to_close(ERROR_INVALID_HANDLE);
    }
    if (CloseHandle(handle_of(source)) == 0) {
        fail_to_close(GetLastError());
    }
}

} // namespace mz::platform
