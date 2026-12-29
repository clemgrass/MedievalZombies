#pragma once

// Archivos de los tests del cocinador: los fixtures del repo, los que cocina el build y una
// carpeta de salida para lo que escriben los tests. Las rutas llegan como definiciones del
// compilador (tests/tools/CMakeLists.txt).

#include "mz/test/files.h"

#include <cstdio>
#include <string>
#include <string_view>

namespace mz::test {

// Un fixture del repo: tests/tools/fixtures/<name>.
inline std::string fixture_path(std::string_view name) {
    return std::string{MZ_COOKER_FIXTURES} + "/" + std::string{name};
}

// Un fixture que exporta y cocina el build: <build>/tests/tools/fixtures/<name>.
inline std::string built_fixture_path(std::string_view name) {
    return std::string{MZ_COOKER_BUILT_FIXTURES} + "/" + std::string{name};
}

// Un archivo en la carpeta de salida de los tests. Cada test usa un nombre propio: CTest los
// corre en paralelo, cada uno en su proceso.
inline std::string output_path(std::string_view name) {
    return std::string{MZ_COOKER_OUTPUT} + "/" + std::string{name};
}

inline bool exists(const std::string &path) {
    return file_ptr{std::fopen(path.c_str(), "rb")} != nullptr;
}

} // namespace mz::test
