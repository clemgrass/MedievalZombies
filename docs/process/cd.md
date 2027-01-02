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
| `cd-windows` | llvm-mingw | Compila la release. Después `check-windows.sh` revisa que el ejecutable solo dependa de DLL de Windows, lleve adentro los recursos, no abra una consola, no lleve símbolos ni guarde la ruta del repo |
| `cd-windows-debug` | llvm-mingw | Compila los tests para Windows y los corre bajo Wine. Después pasa `clang-tidy` por los archivos que solo se compilan para Windows. También toma lo cocinado de `build/debug` |

El resultado queda en `build/<preset>/`. De `cd-linux` salen `game/game`, que es lo que se publica,
y `game/game.debug`, con sus símbolos. Con los dos en la misma carpeta, `gdb` los junta solo. De
`cd-windows`, lo mismo con `game.exe` y `game.exe.debug`.

`build.sh` usa todos los hilos, al compilar y en los tests. `CMAKE_BUILD_PARALLEL_LEVEL=4` y
`CTEST_PARALLEL_LEVEL=4` antes del comando los limitan.

### Los tests de ventanas y Vulkan

No corren en *sniper*: su Mesa es anterior a Vulkan 1.3. El ADR-0041 los compila ahí y los corre en
el contenedor de la CI. Ese reparto es de #145, así que por ahora el preset `cd-linux-debug` los
compila y los deja fuera por su etiqueta (`gpu`, `platform` y `renderer`).

### UBSan sin ASan

En *sniper*, ASan no funciona con GCC 14. Los tests que dependen de él llevan la etiqueta `asan` y
no corren ahí. El paso `cd-linux-ubsan` corre los otros tests de *sanitizers* y falla si no
encuentra ninguno: sin eso, un preset que perdiera UBSan compilaría sin esos tests y pasaría en
verde.

### Los tests de Windows, bajo Wine

Son los mismos que en Linux, menos tres grupos: los que piden un *sanitizer* o la *validation layer*
(etiquetas `sanitizer` y `validation`), que Wine no tiene, y los archivos que no se compilan para
Windows ([testing.md](testing.md#un-test-que-solo-vale-en-un-sistema)).

`build.sh` instala Wine, Xvfb y lavapipe en el contenedor (`install-wine.sh`) y corre todo dentro
de `with-wine.sh`, que resuelve cuatro cosas:

| Qué pasa sin eso | Qué hace |
|---|---|
| Sin una pantalla, Wine no crea superficies de Vulkan. El escritorio de Wine toma la que encuentra al arrancar | Arranca Wine ya adentro de Xvfb |
| Un archivo con acentos en el nombre no se puede crear ni abrir: el contenedor no tiene un idioma configurado, y de ahí saca Wine cómo escribir los nombres | Elige uno con UTF-8 |
| El primer test tarda medio minuto: arma la carpeta de Windows | La arma antes |
| Un test que ya terminó queda "corriendo" hasta el *timeout*. El primero que abre una ventana lanza el escritorio (`explorer.exe`), que hereda su salida de errores, y ctest espera a que se cierre | Deja un programa con ventana abierto durante toda la corrida: el escritorio ya existe, y ningún test lo lanza |

Wine no es Windows: una falla que solo pasa en uno de los dos no se ve aquí.

Para probar el juego a mano, con el Wine de la máquina:

```sh
wine build/cd-windows/game/game.exe
```

## Un build reproducible

Compilar dos veces el mismo commit tiene que dar los mismos bytes, aunque cambien la carpeta y la
hora. Así cualquiera puede comprobar que el binario publicado sale de ese código.

```sh
tools/cd/reproducible.sh
```

Compila cada release (`cd-linux` y `cd-windows`) dos veces desde cero, en rutas distintas, y compara
el ejecutable y sus símbolos. Con el nombre de un preset, prueba solo ese.

| Qué lo rompe | Qué lo arregla |
|---|---|
| La hora | `SOURCE_DATE_EPOCH`, con la fecha del commit. `build.sh` la define, y los presets de release no configuran sin ella |
| La ruta del repo, que queda en los símbolos y en los mensajes de los asserts | `-ffile-prefix-map`, que la cambia por `.`. Va en las banderas del preset para alcanzar también a SDL3 |
| Otro compilador | La imagen, fijada por *digest* |
| Los assets y los shaders | Se cocinan una sola vez y los dos builds copian los mismos |

## Cambiar una versión

Cada una va en un PR `build:`, y después se corren los cuatro presets y `reproducible.sh`.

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
