#!/usr/bin/env bash
# Comprueba que la release de Linux es reproducible: la compila dos veces desde cero, en rutas
# distintas y una después de la otra, y compara los bytes del ejecutable y de sus símbolos.
#
#   tools/cd/reproducible.sh
#
# El primer build es el normal, en build/cd-linux. El segundo ve el repo en otra ruta, de otro
# largo, y queda en build/cd-linux-otra-ruta. Como cd-linux, necesita build/release cocinado.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
first="$root/build/cd-linux"
other_build="$root/build/cd-linux-otra-ruta"
second="$other_build/cd-linux"

# Desde cero: un archivo que no se recompila no prueba nada.
rm -rf "$first" "$other_build"

"$root/tools/cd/build.sh" cd-linux
"$root/tools/cd/build.sh" cd-linux \
    --source-dir /una/carpeta/bastante/mas/larga/que/la/original --build-dir "$other_build"

failed=false
for file in game game.debug; do
    if ! cmp "$first/game/$file" "$second/game/$file"; then
        failed=true
    fi
done
if $failed; then
    echo "Dos builds del mismo commit dieron bytes distintos." >&2
    exit 1
fi
echo "Reproducible: los dos builds dieron los mismos bytes."
sha256sum "$first/game/game"
