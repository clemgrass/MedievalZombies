// mz_pack: junta los recursos ya cocinados en un solo paquete, el que va dentro del ejecutable
// en Release. Lo corre el build (mz_package, en cmake/mz_package.cmake).
//
//   mz_pack <salida.mzpak> <carpeta> <recurso>...
//
// Cada recurso es una ruta relativa a la carpeta, y es también su nombre adentro del paquete.
// Sale con 0 si escribió el paquete. Si no, escribe en stderr qué falló y sale con otro código.

#include "mz/cooker/error.h"
#include "mz/cooker/package.h"

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

int main(int argc, char **argv) {
    const std::span args{argv, static_cast<std::size_t>(argc)};
    if (args.size() < 4) {
        std::fputs("Uso: mz_pack <salida.mzpak> <carpeta> <recurso>...\n", stderr);
        return 2;
    }
    const std::string output = args[1];
    const auto resources = args.subspan(3);
    const std::vector<std::string_view> names{resources.begin(), resources.end()};
    const auto packed = mz::cooker::pack_files(output, args[2], names);
    if (!packed) {
        const std::string message = mz::cooker::format_error(output, packed.error()) + "\n";
        std::fputs(message.c_str(), stderr);
        return 1;
    }
    return 0;
}
