#include "mz/platform/file.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>

namespace mz::platform {
namespace {

int descriptor(const file &source) { return static_cast<int>(source.m_handle); }

} // namespace

file open_file(const char *path) {
    // O_CLOEXEC: si el juego lanza otro programa, no hereda el descriptor.
    const int opened = open(path, O_RDONLY | O_CLOEXEC);
    if (opened < 0) {
        return {.m_error = errno == ENOENT ? file_error::not_found : file_error::open_failed};
    }
    // fstat sobre el descriptor, y no stat sobre la ruta: entre dos búsquedas de la misma ruta
    // el archivo puede cambiar. Con un descriptor recién abierto no falla; si fallara, el
    // struct queda en cero, que no es un archivo regular.
    struct stat info{};
    static_cast<void>(fstat(opened, &info));
    const file source{.m_handle = opened, .m_size = static_cast<std::uint64_t>(info.st_size)};
    if (!S_ISREG(info.st_mode)) {
        close_file(source);
        return {.m_error = file_error::not_a_file};
    }
    return source;
}

file_error read_file_at(const file &source, std::uint64_t offset, std::span<std::byte> out) {
    // Con una resta y no con offset + size, que puede pasar de 2^64 y dar la vuelta.
    if (offset > source.m_size || out.size() > source.m_size - offset) {
        return file_error::end_of_file;
    }
    offset += source.m_start;
    // pread puede leer menos de lo pedido sin que sea un error (nunca pasa de ~2 GiB por
    // llamada), así que se repite con lo que falta. Solo un 0 es el final del archivo.
    while (!out.empty()) {
        const ssize_t count =
            pread(descriptor(source), out.data(), out.size(), static_cast<off_t>(offset));
        if (count < 0) {
            return file_error::read_failed;
        }
        if (count == 0) {
            return file_error::end_of_file;
        }
        out = out.subspan(static_cast<std::size_t>(count));
        offset += static_cast<std::uint64_t>(count);
    }
    return file_error::none;
}

void close_file(const file &source) {
    // En un archivo que solo se leyó no hay escrituras pendientes que puedan fallar: un error
    // es un descriptor que no estaba abierto (EBADF), un bug. platform está debajo de
    // engine/core, así que no tiene MZ_CHECK.
    if (close(descriptor(source)) != 0) {
        const int error = errno;
        std::fprintf(stderr, "platform::close_file: close falló (errno %d)\n", error);
        std::abort();
    }
}

} // namespace mz::platform
