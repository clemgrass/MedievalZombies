#!/usr/bin/env bash
# Instala el CMake de tools/cd/cmake-version desde el tarball oficial de Kitware, verificado
# con su sha256, y escribe en stdout la ruta de su carpeta:
#
#   cmake="$(tools/cd/install-cmake.sh)"
#   "$cmake/bin/cmake" --version
#
# Es para las imágenes de la CD, que traen uno más viejo que el que pide el proyecto.
# tools/cd/build.sh lo instala en la máquina y lo monta en el contenedor.
#
# Cómo se verifica y se guarda está en tools/ci/pinned-tarball.sh. MZ_CMAKE_MIRROR cambia el
# servidor: los tests lo usan para servir un tarball falso con file://.
set -euo pipefail

dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=tools/ci/pinned-tarball.sh
source "$dir/../ci/pinned-tarball.sh"

pin=tools/cd/cmake-version
read_pin "$dir/cmake-version" "$pin"

mirror="${MZ_CMAKE_MIRROR:-https://github.com/Kitware/CMake/releases/download}"
name="cmake-$pinned_version-linux-x86_64"
install_pinned cmake "$mirror/v$pinned_version/$name.tar.gz" bin/cmake "$pin"
echo "$install_dir"
