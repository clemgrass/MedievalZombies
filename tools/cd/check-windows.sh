#!/usr/bin/env bash
# Revisa el ejecutable de Windows que se publica. Lo corre tools/cd/build.sh al terminar
# cd-windows:
#
#   tools/cd/check-windows.sh <carpeta con game.exe y game.exe.debug>
#
#   - solo depende de DLL que trae Windows: SDL3, libc++ y libunwind van adentro;
#   - lleva adentro los recursos del juego, en la sección .mzpak;
#   - no abre una consola al hacerle doble clic;
#   - no lleva símbolos, y los suyos están en game.exe.debug;
#   - ninguno de los dos guarda la ruta del repo: dos carpetas darían bytes distintos.
#
# No lo corre: eso lo hacen los tests bajo Wine (cd-windows-debug).
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Uso: tools/cd/check-windows.sh <carpeta con game.exe y game.exe.debug>" >&2
    exit 2
fi
game="$1/game.exe"
symbols="$1/game.exe.debug"
failed=false

# Las que trae cualquier Windows 10. El UCRT, la biblioteca de C, aparece repartido en DLL con
# nombres api-ms-win-crt-*.
allowed='^(advapi32|cfgmgr32|gdi32|imm32|kernel32|ntdll|ole32|oleaut32|setupapi|shell32|user32|version|winmm|api-ms-win-[a-z0-9-]+)\.dll$'

# Las salidas se guardan en variables y no se pasan por un pipe: así set -e ve el error si la
# herramienta no puede leer el archivo.
imports="$(llvm-readobj --coff-imports "$game")"
libraries="$(sed -n 's/^ *Name: \(.*\.dll\)$/\1/Ip' <<<"$imports" | tr '[:upper:]' '[:lower:]' | sort -u)"
if [[ -z "$libraries" ]]; then
    echo "$game no depende de ninguna DLL: no es el ejecutable que se esperaba."
    failed=true
fi
while IFS= read -r library; do
    if [[ -n "$library" && ! "$library" =~ $allowed ]]; then
        echo "$game depende de $library, que no viene con Windows: tiene que ir adentro."
        failed=true
    fi
done <<<"$libraries"

headers="$(llvm-readobj --file-headers "$game")"
if ! grep -q 'Subsystem: IMAGE_SUBSYSTEM_WINDOWS_GUI' <<<"$headers"; then
    echo "$game abre una consola: le falta WIN32_EXECUTABLE."
    failed=true
fi

sections="$(llvm-readobj --sections "$game")"
# Ninguna parte del código la nombra, así que el enlazador la puede borrar sin avisar (con
# --gc-sections, por ejemplo).
if ! grep -q 'Name: \.mzpak ' <<<"$sections"; then
    echo "$game no lleva los recursos del juego: falta la sección .mzpak."
    failed=true
fi
# Un PE guarda los símbolos en una tabla aparte, que no es una sección, y la información de
# depuración en secciones .debug_*.
if grep -q 'Name: \.debug_' <<<"$sections" || ! grep -q 'SymbolCount: 0$' <<<"$headers"; then
    echo "$game todavía tiene símbolos."
    failed=true
fi
symbol_sections="$(llvm-readobj --sections "$symbols")"
if ! grep -q 'Name: \.debug_info ' <<<"$symbol_sections"; then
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
echo "El ejecutable de Windows: bien. Depende de: ${libraries//$'\n'/, }"
