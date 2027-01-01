#!/usr/bin/env bash
# Instala Wine en el contenedor de llvm-mingw, desde los paquetes de la misma imagen. Corre como
# root, y su salida solo se muestra si falla. Lo llama tools/cd/build.sh.
set -euo pipefail

log=/tmp/install-wine.log
if ! {
    apt-get update &&
        DEBIAN_FRONTEND=noninteractive apt-get install --yes --no-install-recommends wine wine64
} >"$log" 2>&1; then
    cat "$log" >&2
    echo "Falló la instalación de Wine." >&2
    exit 1
fi
