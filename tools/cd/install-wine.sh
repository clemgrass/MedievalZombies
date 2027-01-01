#!/usr/bin/env bash
# Instala en el contenedor de llvm-mingw lo que piden los tests de Windows, desde los paquetes de
# la misma imagen. Corre como root, y su salida solo se muestra si falla. Lo llama
# tools/cd/build.sh; los tests se corren después con tools/cd/with-wine.sh.
#
#   wine, wine64              corren un .exe en Linux
#   xvfb, xauth               una pantalla virtual: sin una, Wine no crea superficies de Vulkan
#   mesa-vulkan-drivers       lavapipe, el driver de Vulkan por software
#   libvulkan1                el loader, que Wine le presenta al .exe como vulkan-1.dll
set -euo pipefail

log=/tmp/install-wine.log
if ! {
    apt-get update &&
        DEBIAN_FRONTEND=noninteractive apt-get install --yes --no-install-recommends \
            wine wine64 xvfb xauth mesa-vulkan-drivers libvulkan1
} >"$log" 2>&1; then
    cat "$log" >&2
    echo "Falló la instalación de Wine." >&2
    exit 1
fi
