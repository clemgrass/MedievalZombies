# shellcheck shell=bash
# Instala una herramienta desde su tarball oficial, con la versión y el sha256 fijados en un
# archivo del repo. No se corre: lo incluyen con source los instaladores de cada herramienta
# (tools/ci/install-blender.sh y tools/cd/install-cmake.sh).
#
# El archivo del pin tiene una línea clave=valor por dato, version= y sha256=, y se lee sin
# ejecutarlo.
#
# La instalación queda en $MZ_TOOLS_DIR/<herramienta>-<versión>, que por defecto es
# ${XDG_CACHE_HOME:-~/.cache}/medievalzombies. Es la caché: si ahí ya está la versión con el
# mismo sha256 (lo dice el marcador .mz-sha256), no baja nada. Si el sha256 del pin cambió,
# reinstala.
#
# El tarball se baja y se extrae en una carpeta temporal dentro de $MZ_TOOLS_DIR, y la carpeta
# final aparece recién con un mv al terminar: una corrida cortada a la mitad no deja una
# instalación incompleta que parezca buena. Un flock evita que dos corridas a la vez se pisen.
#
# Todos los mensajes van a stderr: stdout es de quien llama.

# read_pin <archivo del pin> <su ruta en los mensajes>
#
# Deja pinned_version y pinned_sha256, o termina con un error si alguno no tiene su forma.
read_pin() {
    local pin="$1" shown="$2"
    pinned_version="$(sed -n 's/^version=//p' "$pin" | tr -d '[:space:]')"
    pinned_sha256="$(sed -n 's/^sha256=//p' "$pin" | tr -d '[:space:]')"
    if [[ ! "$pinned_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
        echo "$shown: version tiene que ser X.Y.Z, y dice: '$pinned_version'" >&2
        exit 1
    fi
    if [[ ! "$pinned_sha256" =~ ^[0-9a-f]{64}$ ]]; then
        echo "$shown: sha256 tiene que tener 64 dígitos hexadecimales, y dice:" \
            "'$pinned_sha256'" >&2
        exit 1
    fi
}

# install_pinned <herramienta> <url> <programa> <ruta del pin en los mensajes>
#
# <programa> es la ruta, dentro del tarball y sin su carpeta de primer nivel, de un archivo que
# tiene que poder ejecutarse. Usa lo que dejó read_pin, y deja install_dir.
install_pinned() {
    local tool="$1" url="$2" program="$3" shown="$4"
    local tools_dir="${MZ_TOOLS_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/medievalzombies}"
    local archive="${url##*/}"
    install_dir="$tools_dir/$tool-$pinned_version"
    local marker="$install_dir/.mz-sha256"

    mkdir -p "$tools_dir"
    local lock
    exec {lock}>"$tools_dir/.$tool.lock"
    flock "$lock"

    if [[ -f "$marker" && "$(<"$marker")" == "$pinned_sha256" ]]; then
        echo "$tool $pinned_version ya está en la caché: $install_dir" >&2
        return
    fi

    # Sin local: el trap corre al salir del script, cuando la función ya terminó.
    pinned_tmp="$(mktemp -d "$tools_dir/.$tool-XXXXXX")"
    trap 'rm -rf "$pinned_tmp"' EXIT

    echo "Bajando $url" >&2
    curl --fail --location --silent --show-error --retry 3 --output "$pinned_tmp/$archive" "$url"

    local actual
    actual="$(sha256sum "$pinned_tmp/$archive" | cut -d ' ' -f 1)"
    if [[ "$actual" != "$pinned_sha256" ]]; then
        echo "El sha256 de $archive no coincide con $shown." >&2
        echo "  fijado: $pinned_sha256" >&2
        echo "  bajado: $actual" >&2
        echo "No se instaló nada." >&2
        exit 1
    fi

    echo "Extrayendo en $install_dir" >&2
    mkdir "$pinned_tmp/root"
    tar -xf "$pinned_tmp/$archive" -C "$pinned_tmp/root" --strip-components=1
    if [[ ! -x "$pinned_tmp/root/$program" ]]; then
        echo "El tarball no trae $program." >&2
        exit 1
    fi
    echo "$pinned_sha256" >"$pinned_tmp/root/.mz-sha256"

    # Una instalación vieja (de otro sha256) se reemplaza entera.
    rm -rf "$install_dir"
    mv -T "$pinned_tmp/root" "$install_dir"
}
