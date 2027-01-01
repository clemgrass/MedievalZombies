#!/usr/bin/env bash
# Instala el Blender de tools/ci/blender-version desde su tarball oficial, verificado con
# su sha256, y escribe en stdout la ruta del binario. Lo usan la CI y la máquina del
# autor, sin root:
#
#   blender="$(tools/ci/install-blender.sh)"
#   "$blender" -b --version
#
# Los mensajes van a stderr: stdout es solo la ruta, para que quien lo llama la use tal
# cual. Nunca usa el blender del PATH.
#
# Queda en $MZ_TOOLS_DIR/blender-<versión>, que es también la caché: cómo se verifica, se
# guarda y se reinstala está en tools/ci/pinned-tarball.sh.
#
# MZ_BLENDER_MIRROR cambia el servidor (por defecto, https://download.blender.org/release).
# Los tests lo usan para servir un tarball falso con file://.
set -euo pipefail

dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=tools/ci/pinned-tarball.sh
source "$dir/pinned-tarball.sh"

pin=tools/ci/blender-version
read_pin "$dir/blender-version" "$pin"

# download.blender.org agrupa las versiones por serie: Blender5.2/blender-5.2.2-...
mirror="${MZ_BLENDER_MIRROR:-https://download.blender.org/release}"
name="blender-$pinned_version-linux-x64"
install_pinned blender "$mirror/Blender${pinned_version%.*}/$name.tar.xz" blender "$pin"
echo "$install_dir/blender"
