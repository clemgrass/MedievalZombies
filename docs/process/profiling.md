# Medir con Tracy

[Tracy](https://github.com/wolfpld/tracy) muestra en qué se fue el tiempo de cada frame
([ADR-0021](../adr/0021-herramientas-de-depuracion.md)). Tiene dos partes, que **tienen que
ser de la misma versión, la 0.15.1**:

- **El cliente** va dentro del juego, solo en el preset `relwithdebinfo`. Lo baja CMake
  (`cmake/mz_tracy.cmake`).
- **El servidor** es el programa que muestra las zonas. No está en los repositorios de Arch.

## Conseguir el servidor

El release oficial ya lo trae compilado para Linux:

```sh
(
    set -e
    mkdir -p ~/.cache/medievalzombies/tracy-0.15.1
    cd ~/.cache/medievalzombies/tracy-0.15.1
    curl -LO https://github.com/wolfpld/tracy/releases/download/v0.15.1/linux-0.15.1.zip
    echo "c12aee5fef5ccdd0fa5f63e972e9d27a914854214b3fe6b357c1acbc814735fb  linux-0.15.1.zip" | sha256sum -c
    unzip -o linux-0.15.1.zip
    chmod +x tracy-*        # el zip no guarda los permisos
)
```

- `tracy-profiler-x86_64.AppImage`: la ventana con la línea de tiempo.
- `tracy-capture`: graba a un archivo, sin ventana.
- `tracy-csvexport`: pasa una grabación a una tabla, con el tiempo de cada zona.

También se puede compilar desde el código que ya bajó CMake, que es de la versión correcta
por construcción. Para `tracy-capture`, después de configurar `relwithdebinfo`:

```sh
cmake -S build/relwithdebinfo/_deps/tracy-src/capture -B build/tracy-server \
    -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/tracy-server
```

## Ver el juego

```sh
cmake --workflow --preset relwithdebinfo
./build/relwithdebinfo/game/game &
~/.cache/medievalzombies/tracy-0.15.1/tracy-profiler-x86_64.AppImage -a 127.0.0.1
```

Tracy se conecta al juego que ya está abierto. Arriba está la fila de frames y abajo, las
zonas de cada uno. Para grabar cinco segundos sin ventana:

```sh
~/.cache/medievalzombies/tracy-0.15.1/tracy-capture -a 127.0.0.1 -o /tmp/juego.tracy -s 5
~/.cache/medievalzombies/tracy-0.15.1/tracy-csvexport /tmp/juego.tracy
```

**Una medición del protocolo ([ADR-0020](../adr/0020-requisitos-y-presupuestos-de-rendimiento.md))
nunca se hace con el servidor conectado:** mientras graba, Tracy pide memoria.

## Anotar una función

Las macros están en `mz/core/zone.h`, y van en la primera línea de la función:

| Macro | Para qué | `debug` | `relwithdebinfo` | `release` |
|---|---|---|---|---|
| `MZ_ZONE();` | Un sistema o un paso de un proceso: corre pocas veces por frame | Traza | Zona de Tracy | Nada |
| `MZ_TRACE_ONLY();` | Lo que corre por elemento: por vértice, por triángulo, por arista | Traza | Nada | Nada |
| `MZ_FRAME_MARK();` | El fin de un frame. Va una sola vez, en el loop del juego | Nada | Fin de frame | Nada |
| `MZ_PLOT("alfa", alpha);` | Un número que cambia con el tiempo. Va donde se conoce, no en la primera línea | Nada | Gráfico con ese nombre | Nada |

- La **traza** de `debug` es para comprobar que los diagramas siguen el orden real de las
  llamadas ([ADR-0030](../adr/0030-diagramas-tecnicos.md)). Todavía no la lee nadie: la usa
  la fila CI8 del [roadmap](../plans/roadmap.md).
- Pueden quedar sin macro una cuenta o una comparación mínima, como `side_of()` o
  `twice_area()`, y un ayudante que corre una o dos veces dentro de un paso que ya tiene su
  zona. Una función que un diagrama dibuja la lleva siempre.
- Ningún otro archivo nombra a Tracy: lo revisa `tools/ci/cpp-subset.sh`.
- `tools/ci/zones.sh` revisa los binarios: en `release` no queda nada de esto, y en
  `relwithdebinfo` hay exactamente una zona por cada `MZ_ZONE`.

## Tracy o `perf`

- **Tracy mide lo que marcaste, cada vez que corre.** Sirve para un frame puntual: qué paso
  del corte tardó en el tajo que dio un tirón. No sirve para una función que tarda unos
  nanosegundos, porque la zona cuesta lo mismo.
- **`perf` interrumpe el programa muchas veces por segundo** y anota qué función estaba
  corriendo. No hay que marcar nada y llega hasta la instrucción, pero da un promedio: un
  frame lento entre mil no se ve.

## Cómo está configurado

- **`TRACY_ON_DEMAND`:** graba solo con un servidor conectado. Sin esa opción guarda todo
  desde que arranca el juego, sin tope.
- **`TRACY_ONLY_LOCALHOST`:** el juego escucha solo en esta máquina (puerto 8086). Por
  defecto aceptaría conexiones de toda la red.
- **`TRACY_NO_CRASH_HANDLER`:** Tracy no captura `SIGABRT` ni las otras señales, así que un
  `assert` que falla aborta como siempre.

## Cambiar la versión

En el mismo PR: la versión y el `URL_HASH` en `cmake/mz_tracy.cmake`, y la versión y el
`sha256` del servidor en esta guía.
