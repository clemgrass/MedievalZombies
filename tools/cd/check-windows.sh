#!/usr/bin/env bash
# Prueba el toolchain file de Windows (cmake/toolchains/llvm-mingw.cmake) con el programa mínimo
# de tests/cd/windows_minimal. Lo corre tools/cd/build.sh al terminar cd-windows:
#
#   tools/cd/check-windows.sh <carpeta de build del programa>
#
#   - compila;
#   - el .exe solo depende de DLL que trae Windows: libc++ y libunwind van adentro;
#   - corre bajo Wine y escribe lo que tiene que escribir.
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Uso: tools/cd/check-windows.sh <carpeta de build del programa>" >&2
    exit 2
fi
build_dir="$1"

cmake -S tests/cd/windows_minimal -B "$build_dir" -G Ninja --fresh \
    --toolchain "$PWD/cmake/toolchains/llvm-mingw.cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir"

exe="$build_dir/windows_minimal.exe"
imports="$(llvm-readobj --coff-imports "$exe")"
libraries="$(sed -n 's/^ *Name: \(.*\.dll\)$/\1/Ip' <<<"$imports" | sort -u)"
# El UCRT aparece repartido en DLL con nombres api-ms-win-crt-*.
unexpected="$(grep -viE '^(kernel32|ntdll|api-ms-win-[a-z0-9-]+)\.dll$' <<<"$libraries" || true)"
if [[ -z "$libraries" || -n "$unexpected" ]]; then
    echo "$exe tenía que depender solo de DLL de Windows, y pide: ${libraries//$'\n'/, }"
    exit 1
fi

# La carpeta donde Wine arma su Windows tiene que ser del usuario, y /tmp es de root.
# WINEDEBUG=-all: sin los avisos del propio Wine. El programa escribe \r\n.
prefix="$(mktemp -d)"
trap 'rm -rf "$prefix"' EXIT
output="$(WINEPREFIX="$prefix" WINEDEBUG=-all wine "$exe" | tr -d '\r')"
if [[ "$output" != "Windows, 64 bits: 1 + 2 + 3 = 6" ]]; then
    echo "$exe escribió otra cosa bajo Wine: '$output'"
    exit 1
fi
echo "El toolchain de Windows: bien. El .exe depende de: ${libraries//$'\n'/, }"
