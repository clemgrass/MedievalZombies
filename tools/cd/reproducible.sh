#!/usr/bin/env bash
# Comprueba que una release es reproducible: la compila dos veces desde cero, en rutas distintas y
# una después de la otra, y compara los bytes del ejecutable y de sus símbolos.
#
#   tools/cd/reproducible.sh [cd-linux|cd-windows]
#
# Sin argumentos, las dos. El primer build es el normal, en build/<preset>. El segundo ve el repo
# en otra ruta, de otro largo, y queda en build/<preset>-otra-ruta. Como los presets, necesita
# build/release cocinado.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

presets=("$@")
if [[ ${#presets[@]} -eq 0 ]]; then
    presets=(cd-linux cd-windows)
fi
for preset in "${presets[@]}"; do
    if [[ "$preset" != cd-linux && "$preset" != cd-windows ]]; then
        echo "Uso: tools/cd/reproducible.sh [cd-linux|cd-windows]" >&2
        exit 2
    fi
done

for preset in "${presets[@]}"; do
    first="$root/build/$preset"
    other_build="$root/build/$preset-otra-ruta"
    second="$other_build/$preset"
    game=game
    if [[ "$preset" == cd-windows ]]; then
        game=game.exe
    fi

    # Desde cero: un archivo que no se recompila no prueba nada.
    rm -rf "$first" "$other_build"

    "$root/tools/cd/build.sh" "$preset"
    "$root/tools/cd/build.sh" "$preset" \
        --source-dir /una/carpeta/bastante/mas/larga/que/la/original --build-dir "$other_build"

    failed=false
    for file in "$game" "$game.debug"; do
        if ! cmp "$first/game/$file" "$second/game/$file"; then
            failed=true
        fi
    done
    if $failed; then
        echo "Dos builds de $preset del mismo commit dieron bytes distintos." >&2
        exit 1
    fi
    echo "$preset es reproducible: los dos builds dieron los mismos bytes."
    sha256sum "$first/game/$game"
done
