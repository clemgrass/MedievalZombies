#!/usr/bin/env bash
# Las macros de mz/core/zone.h, y las CVars, en los binarios de los dos presets que no corren
# tests. Lee los símbolos de un build ya compilado:
#
#   tools/ci/zones.sh <preset> [carpeta-de-build]
#
#   release          no queda nada: ni Tracy, ni una zona, ni la traza de debug, ni el registro
#                    de CVars
#   relwithdebinfo   cada módulo del engine tiene exactamente una zona por cada MZ_ZONE de su
#                    código. Así, ninguna MZ_TRACE_ONLY, la de las funciones que corren por
#                    elemento, deja una
#
# La carpeta de build por defecto es build/<preset>. Lo corre tools/ci/build.sh al terminar.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

if [[ $# -lt 1 || $# -gt 2 || ! "$1" =~ ^(release|relwithdebinfo)$ ]]; then
    echo "Uso: tools/ci/zones.sh <release|relwithdebinfo> [carpeta-de-build]" >&2
    exit 2
fi
preset="$1"
build_dir="${2:-$root/build/$preset}"

# Los símbolos de un binario, con sus nombres de C++. Se guardan en una variable y no se pasan
# por un pipe a grep: así set -e ve el error si llvm-nm no puede leer el archivo.
symbols_of() {
    llvm-nm --demangle "$1"
}

failed=false

if [[ "$preset" == release ]]; then
    for binary in "$build_dir"/engine/*/libengine_*.a "$build_dir/game/game"; do
        symbols="$(symbols_of "$binary")"
        if found="$(grep -iE 'tracy|mz_zone|trace_function|cvar' <<<"$symbols")"; then
            while IFS= read -r symbol; do
                echo "${binary##*/}: no tendría que estar en release: $symbol"
            done <<<"$found"
            failed=true
        fi
    done
else
    total=0
    for module in "$root"/engine/*/; do
        name="$(basename "$module")"
        # grep sale con 1 si no encuentra nada, y un módulo sin zonas es válido.
        written="$({ grep -rhE '^[[:space:]]*MZ_ZONE\(\);' "$module" || true; } | wc -l)"
        symbols="$(symbols_of "$build_dir/engine/$name/libengine_$name.a")"
        compiled="$({ grep -F 'mz_zone_place' <<<"$symbols" || true; } | wc -l)"
        if [[ "$written" -ne "$compiled" ]]; then
            echo "engine_$name: $written MZ_ZONE en el código y $compiled zonas en el binario"
            failed=true
        fi
        total=$((total + written))
    done
    # Sin esto, un patrón que dejara de encontrar las macros compararía 0 con 0 y pasaría.
    if [[ "$total" -eq 0 ]]; then
        echo "No se encontró ninguna MZ_ZONE en engine/: no se revisó nada."
        failed=true
    fi
fi

if $failed; then
    exit 1
fi
echo "Zonas de $preset: bien"
