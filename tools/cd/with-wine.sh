#!/usr/bin/env bash
# Corre un comando con Wine listo y una pantalla virtual (Xvfb). Lo usa tools/cd/build.sh para
# los tests de Windows, dentro del contenedor donde corrió tools/cd/install-wine.sh.
#
#   tools/cd/with-wine.sh <comando> [argumentos...]
#
# Cada test es un .exe aparte. El primero que corre bajo Wine arma su carpeta de Windows
# (WINEPREFIX), que tarda medio minuto, y arranca wineserver, el proceso que hace de kernel. Aquí se
# hacen antes las dos cosas, para que ese tiempo no caiga en un test.
set -euo pipefail

if [[ $# -eq 0 ]]; then
    echo "Uso: tools/cd/with-wine.sh <comando> [argumentos...]" >&2
    exit 2
fi

# Wine pasa los nombres de archivo de Windows a los de Linux con la codificación del idioma. El
# contenedor no tiene uno configurado, y así un nombre con acentos no se puede crear ni abrir.
export LC_ALL=C.UTF-8

# Todo lo de Wine va dentro de la pantalla virtual, también su arranque. El escritorio de Wine toma
# la pantalla que encuentra al nacer, y lo comparten todos los programas: si naciera sin una, los
# primeros tests no podrían crear superficies de Vulkan.
if [[ -z "${DISPLAY:-}" ]]; then
    # Más grande que 1920×1080, la ventana más grande de los tests: Windows achica una que no entra.
    exec xvfb-run --auto-servernum --server-args="-screen 0 2560x1440x24" \
        bash "${BASH_SOURCE[0]}" "$@"
fi

# Sin los avisos del propio Wine, y sin que ofrezca instalar Mono ni Gecko, que nadie usa.
export WINEDEBUG=-all
export WINEDLLOVERRIDES="mscoree=;mshtml="

# --persistent: wineserver sigue vivo entre un test y el siguiente. Va primero, porque falla si ya
# hay uno, y wineboot arrancaría el suyo. Pide que la carpeta exista; wineboot la llena.
mkdir -p "${WINEPREFIX:-$HOME/.wine}"
wineserver --persistent
trap 'wineserver --kill' EXIT
wineboot --init

# Un programa con una ventana, abierto hasta el final: mantiene vivo el escritorio de Wine
# (explorer.exe). Sin él, el escritorio se cierra cuando no quedan ventanas, el próximo test que
# abre una lo vuelve a lanzar, y el escritorio hereda su salida de errores. ctest espera a que esa
# salida se cierre: el test ya terminó, y sigue "corriendo" hasta que se cierre el escritorio.
wine notepad >/dev/null 2>&1 &

"$@"
