#pragma once

// Leer y escribir archivos en los tests, y contar los que el proceso tiene abiertos.

#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace mz::test {

struct file_closer {
    void operator()(std::FILE *file) const { std::fclose(file); }
};
using file_ptr = std::unique_ptr<std::FILE, file_closer>;

// Todo el archivo, o nada si no se puede abrir.
inline std::vector<std::byte> read_file(const std::string &path) {
    const file_ptr file{std::fopen(path.c_str(), "rb")};
    std::vector<std::byte> bytes;
    if (file == nullptr) {
        return bytes;
    }
    std::array<std::byte, 4096> chunk{};
    std::size_t read = 0;
    while ((read = std::fread(chunk.data(), 1, chunk.size(), file.get())) > 0) {
        bytes.insert(bytes.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(read));
    }
    return bytes;
}

// Escribe el archivo entero, pisando el que hubiera. false si no se pudo.
inline bool write_file(const std::string &path, std::span<const std::byte> bytes) {
    const file_ptr file{std::fopen(path.c_str(), "wb")};
    // Sin bytes, data() puede ser nulo, y fwrite no lo acepta ni con tamaño 0.
    return file != nullptr &&
           (bytes.empty() ||
            std::fwrite(bytes.data(), 1, bytes.size(), file.get()) == bytes.size()) &&
           std::fflush(file.get()) == 0;
}

// Cuántos descriptores tiene abiertos el proceso: Linux muestra uno por entrada en
// /proc/self/fd. Cuenta también el de recorrer esa carpeta, siempre uno, así que sirve para
// comparar un antes y un después.
inline std::ptrdiff_t open_descriptors() {
    return std::distance(std::filesystem::directory_iterator{"/proc/self/fd"},
                         std::filesystem::directory_iterator{});
}

} // namespace mz::test
