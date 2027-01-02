#!/usr/bin/env bash
# Corre un preset de la CD en su contenedor, con el mismo comando en la máquina del autor y en
# la CD. Necesita Docker.
#
#   tools/cd/build.sh <preset> [--source-dir <ruta>] [--build-dir <carpeta>]
#
#   cd-linux         la release de Linux, en sniper. Después revisa el ejecutable
#                    (tools/cd/check-linux.sh)
#   cd-linux-debug   los tests en sniper, con UBSan
#   cd-windows       la release de Windows, con llvm-mingw. Después revisa el ejecutable
#                    (tools/cd/check-windows.sh)
#   cd-windows-debug los tests de Windows, bajo Wine y con una pantalla virtual
#                    (tools/cd/with-wine.sh). Después, clang-tidy sobre los archivos que solo se
#                    compilan para Windows (tools/ci/clang-tidy.sh)
#
# Los modelos y los shaders ya tienen que estar cocinados, porque las imágenes no tienen Blender
# ni glslc: los presets de release los toman de build/release, y los de debug, de build/debug.
#
#   cmake --preset release && cmake --build --preset release --target assets shaders
#   cmake --preset debug && cmake --build --preset debug --target assets shaders tools_fixtures
#
# tools_fixtures es el cubo de prueba de tests/tools/: solo lo usan los tests.
#
# El repo se monta en su misma ruta, así que el build queda en build/<preset>, con el usuario de
# quien lo corre. Dos opciones cambian eso, para compilar el mismo código en otra ruta
# (tools/cd/reproducible.sh):
#
#   --source-dir   la ruta del repo dentro del contenedor
#   --build-dir    la carpeta de la máquina que hace de build/
#
# SOURCE_DATE_EPOCH es la fecha del último commit, salvo que ya venga definida.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

usage() {
    echo "Uso: tools/cd/build.sh <cd-linux|cd-linux-debug|cd-windows|cd-windows-debug>" \
        "[--source-dir <ruta>] [--build-dir <carpeta>]" >&2
    exit 2
}

[[ $# -ge 1 ]] || usage
preset="$1"
shift
source_dir="$root"
build_dir="$root/build"
while [[ $# -gt 0 ]]; do
    [[ $# -ge 2 ]] || usage
    case "$1" in
        --source-dir) source_dir="$2" ;;
        --build-dir) build_dir="$2" ;;
        *) usage ;;
    esac
    shift 2
done

# setup corre como root antes del build, y check, después y con el usuario. runner va delante del
# comando que configura, compila y prueba.
setup=true
check=true
runner=
cooked=release
cooked_targets="assets shaders"
case "$preset" in
    cd-linux)
        image_name=sniper
        check="bash tools/cd/check-linux.sh build/cd-linux/game"
        ;;
    cd-linux-debug)
        image_name=sniper
        cooked=debug
        cooked_targets="assets shaders tools_fixtures"
        ;;
    cd-windows)
        image_name=llvm-mingw
        check="bash tools/cd/check-windows.sh build/cd-windows/game"
        ;;
    cd-windows-debug)
        image_name=llvm-mingw
        cooked=debug
        cooked_targets="assets shaders tools_fixtures"
        setup="bash tools/cd/install-wine.sh"
        runner="bash tools/cd/with-wine.sh"
        check="bash tools/ci/clang-tidy.sh build/cd-windows-debug _windows"
        ;;
    *) usage ;;
esac

image="$(sed -n "s/^$image_name=//p" "$root/tools/cd/images")"
if [[ ! "$image" =~ @sha256:[0-9a-f]{64}$ ]]; then
    echo "tools/cd/images: $image_name tiene que ser una imagen con su digest, y dice: '$image'" >&2
    exit 1
fi
if [[ ! -d "$root/build/$cooked" ]]; then
    echo "Falta build/$cooked, con los modelos y los shaders ya cocinados:" >&2
    echo "  cmake --preset $cooked && cmake --build --preset $cooked --target $cooked_targets" >&2
    exit 1
fi

cmake_dir="$("$root/tools/cd/install-cmake.sh")"
epoch="${SOURCE_DATE_EPOCH:-$(git -C "$root" log -1 --format=%ct)}"

# Los puntos de montaje: si no existieran, Docker los crearía como root.
mkdir -p "$build_dir/$cooked" "$root/build"
build_dir="$(cd "$build_dir" && pwd)"

# HOME es del usuario, y no /tmp: Wine arma ahí su carpeta, y se niega si el dueño es otro.
# shellcheck disable=SC2016 # Las variables se expanden dentro del contenedor.
inside='
set -euo pipefail
$SETUP
install --directory --owner="$HOST_UID" --group="$HOST_GID" /home/mz
exec setpriv --reuid="$HOST_UID" --regid="$HOST_GID" --clear-groups \
    env HOME=/home/mz PATH="/opt/mz-cmake/bin:$PATH" bash -euo pipefail -c "
        $RUNNER cmake --workflow --preset $PRESET
        $CHECK"
'

docker run --rm \
    --volume "$root:$source_dir" --workdir "$source_dir" \
    --volume "$build_dir:$source_dir/build" \
    --volume "$root/build/$cooked:$source_dir/build/$cooked:ro" \
    --volume "$cmake_dir:/opt/mz-cmake:ro" \
    --env HOST_UID="$(id -u)" --env HOST_GID="$(id -g)" \
    --env SOURCE_DATE_EPOCH="$epoch" \
    --env CMAKE_BUILD_PARALLEL_LEVEL \
    --env CTEST_PARALLEL_LEVEL="${CTEST_PARALLEL_LEVEL:-$(nproc)}" \
    --env PRESET="$preset" --env SETUP="$setup" --env CHECK="$check" --env RUNNER="$runner" \
    "$image" bash -c "$inside"
