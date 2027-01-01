# Los builds de la CD en local

La CD ([ADR-0035](../adr/0035-cd-y-distribucion.md) y
[ADR-0041](../adr/0041-entornos-de-prueba-y-herramientas-de-la-cd.md)) compila el juego en dos
imágenes fijadas: el SDK de *sniper* para Linux y llvm-mingw para Windows. Todavía no hay un
workflow que la corra (#145), pero sus builds ya se hacen en la máquina, con el mismo comando que
va a usar.

## Compilar

Hace falta Docker. Las imágenes no tienen Blender ni `glslc`, así que los modelos y los shaders se
cocinan antes, en la máquina. El target `assets` incluye el paquete que va dentro del ejecutable
(`game.mzpak`):

```sh
cmake --preset release && cmake --build --preset release --target assets shaders
tools/cd/build.sh cd-linux
```

| Preset | Imagen | Qué hace |
|---|---|---|
| `cd-linux` | *sniper*, GCC 14 | Compila la release. Después `check-linux.sh` revisa que el ejecutable solo dependa de la glibc, lleve adentro los recursos, no lleve símbolos ni guarde la ruta del repo |
| `cd-linux-debug` | *sniper*, GCC 14 | Compila con UBSan y corre los tests que no usan ventanas ni Vulkan. Toma lo cocinado de `build/debug`: antes hay que compilar el preset `debug` |
| `cd-windows` | llvm-mingw | Configura la release, y prueba el *toolchain file* con un programa mínimo bajo Wine. Compilar el juego llega con #141 |

El resultado queda en `build/<preset>/`. De `cd-linux` salen `game/game`, que es lo que se publica,
y `game/game.debug`, con sus símbolos. Con los dos en la misma carpeta, `gdb` los junta solo.

`build.sh` usa todos los hilos. `CMAKE_BUILD_PARALLEL_LEVEL=4` antes del comando lo limita.

### Los tests de ventanas y Vulkan

No corren en *sniper*: su Mesa es anterior a Vulkan 1.3. El ADR-0041 los compila ahí y los corre en
el contenedor de la CI. Ese reparto es de #145, así que por ahora el preset `cd-linux-debug` los
compila y los deja fuera por su etiqueta (`gpu`, `platform` y `renderer`).

### UBSan sin ASan

En *sniper*, ASan no funciona con GCC 14. Los tests que dependen de él llevan la etiqueta `asan` y
no corren ahí. El paso `cd-linux-ubsan` corre los otros tests de *sanitizers* y falla si no
encuentra ninguno: sin eso, un preset que perdiera UBSan compilaría sin esos tests y pasaría en
verde.

## Un build reproducible

Compilar dos veces el mismo commit tiene que dar los mismos bytes, aunque cambien la carpeta y la
hora. Así cualquiera puede comprobar que el binario publicado sale de ese código.

```sh
tools/cd/reproducible.sh
```

Compila `cd-linux` dos veces desde cero, en rutas distintas, y compara `game` y `game.debug`.

| Qué lo rompe | Qué lo arregla |
|---|---|
| La hora | `SOURCE_DATE_EPOCH`, con la fecha del commit. `build.sh` la define, y los presets de release no configuran sin ella |
| La ruta del repo, que queda en los símbolos y en los mensajes de los asserts | `-ffile-prefix-map`, que la cambia por `.`. Va en las banderas del preset para alcanzar también a SDL3 |
| Otro compilador | La imagen, fijada por *digest* |
| Los assets y los shaders | Se cocinan una sola vez y los dos builds copian los mismos |

## Cambiar una versión

Cada una va en un PR `build:`, y después se corren `cd-linux`, `cd-linux-debug`, `cd-windows` y
`reproducible.sh`.

- **Una imagen:** su *digest* está en `tools/cd/images`. El de la última versión sale de
  `docker pull <imagen>` y `docker images --digests`. Va por *digest* y no por *tag* porque un *tag*
  se puede mover a otra imagen sin avisar. Las versiones del comentario se actualizan a mano.
- **CMake:** `tools/cd/cmake-version`. El `sha256` está en `cmake-<versión>-SHA-256.txt`, en la
  release de Kitware. `tools/cd/install-cmake.sh` lo instala en `~/.cache/medievalzombies/`, como a
  Blender ([ci.md](ci.md#blender)).
- **GoogleTest, SDL3 y los headers de Vulkan:** la versión y el `sha256` están en
  `cmake/mz_gtest.cmake`, `cmake/mz_sdl3.cmake` y `cmake/mz_vulkan.cmake`. Son las mismas del
  snapshot de la CI: cambian junto con `tools/ci/archive-date`.
- **Wine:** sale de los paquetes de la imagen de llvm-mingw, sin fijar.
