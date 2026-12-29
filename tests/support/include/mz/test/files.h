#pragma once

// Leer archivos en los tests.

#include <array>
#include <cstddef>
#include <cstdio>
#include <memory>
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

} // namespace mz::test
