#!/usr/bin/env bash
# Revisa el ejecutable de Linux que se publica. Lo corre tools/cd/build.sh al terminar cd-linux:
#
#   tools/cd/check-linux.sh <carpeta con game y game.debug>
#
#   - solo depende de la glibc: ni SDL3 ni libstdc++ ni libvulkan, que el jugador puede no tener
#     o tener en otra versión;
#   - lleva adentro los recursos del juego, en la sección .mzpak;
#   - no lleva símbolos, y los suyos están en game.debug;
#   - ninguno de los dos guarda la ruta del repo: dos carpetas darían bytes distintos.
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Uso: tools/cd/check-linux.sh <carpeta con game y game.debug>" >&2
    exit 2
fi
game="$1/game"
symbols="$1/game.debug"
failed=false

# Los pedazos de la glibc: hasta la 2.33 venía partida en varias bibliotecas.
allowed='^(libc|libm|libdl|librt|libpthread)\.so\.[0-9]+$|^ld-linux-x86-64\.so\.2$'

# Las salidas se guardan en variables y no se pasan por un pipe: así set -e ve el error si la
# herramienta no puede leer el archivo.
dynamic="$(readelf --dynamic --wide "$game")"
needed="$(sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' <<<"$dynamic")"
if [[ -z "$needed" ]]; then
    echo "$game no depende de ninguna biblioteca: no es el ejecutable que se esperaba."
    failed=true
fi
while IFS= read -r library; do
    if [[ -n "$library" && ! "$library" =~ $allowed ]]; then
        echo "$game depende de $library: tiene que ir adentro o cargarse en runtime."
        failed=true
    fi
done <<<"$needed"

sections="$(readelf --section-headers --wide "$game")"
# Ninguna parte del código la nombra, así que el enlazador la puede borrar sin avisar (con
# --gc-sections, por ejemplo).
if ! grep -q ' \.mzpak ' <<<"$sections"; then
    echo "$game no lleva los recursos del juego: falta la sección .mzpak."
    failed=true
fi
if grep -qE ' \.(symtab|debug_[a-z]+) ' <<<"$sections"; then
    echo "$game todavía tiene símbolos."
    failed=true
fi
symbol_sections="$(readelf --section-headers --wide "$symbols")"
if ! grep -q ' \.debug_info ' <<<"$symbol_sections"; then
    echo "$symbols no tiene la información de depuración."
    failed=true
fi

for file in "$game" "$symbols"; do
    if grep --quiet --text --fixed-strings "$PWD/" "$file"; then
        echo "$file guarda la ruta del repo ($PWD/):"
        grep --text --only-matching --extended-regexp "$PWD/[[:alnum:]_./-]*" "$file" |
            sort -u | head -5
        failed=true
    fi
done

if $failed; then
    exit 1
fi
echo "El ejecutable de Linux: bien. Depende de: ${needed//$'\n'/, }"
