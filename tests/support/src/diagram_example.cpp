#include "mz/test/diagram_example.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>

namespace mz::test {

namespace {

// Lo que tiene un archivo de texto, o vacío si no se puede leer.
std::string contents_of(const std::string &path) {
    std::string text;
    std::FILE *file = std::fopen(path.c_str(), "r");
    if (file == nullptr) {
        return text;
    }
    std::array<char, 1024> chunk{};
    std::size_t read = 0;
    while ((read = std::fread(chunk.data(), 1, chunk.size(), file)) > 0) {
        text.append(chunk.data(), read);
    }
    static_cast<void>(std::fclose(file));
    return text;
}

} // namespace

void expect_diagram_example(std::string_view file_name, std::string_view example,
                            std::string_view build_dir, std::string_view committed_dir) {
    const std::string path = std::format("{}/{}", build_dir, file_name);
    std::FILE *file = std::fopen(path.c_str(), "w");
    if (file == nullptr) {
        FAIL() << "No se pudo abrir " << path << ".";
    }
    EXPECT_EQ(std::fwrite(example.data(), 1, example.size(), file), example.size());
    EXPECT_EQ(std::fclose(file), 0);

    // El del repo tiene que ser este: si no, el diagrama muestra números viejos.
    const std::string committed_path = std::format("{}/{}", committed_dir, file_name);
    EXPECT_EQ(contents_of(committed_path), example)
        << "El ejemplo del diagrama cambió. Copia " << path << " a " << committed_path
        << " y regenera el SVG (docs/diagramas/README.md).";
}

} // namespace mz::test
