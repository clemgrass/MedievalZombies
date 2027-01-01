# ADR-0041: Dónde corren los tests de la CD y de dónde salen sus herramientas

- **Estado:** Aceptado
- **Fecha:** 2027-01-01
- **Ticket:** #216
- **Reemplaza / Reemplazado por:** reemplaza una parte de la Decisión 9 del ADR-0035 (con qué
  *sanitizers* y en qué contenedor corren los tests de `debug` de Linux, qué tests corren bajo
  Wine, y que `StateHashLevelsTest` sí compara su hash guardado en la CD), una parte de la
  Decisión 5 del ADR-0011 ("todo corre en el preset Debug, con ASan y UBSan") y una parte de la
  Decisión 7 del ADR-0006 (`debug` lleva ASan), las dos solo para la CD. También reemplaza, en la
  CD, de dónde sale GoogleTest (ADR-0011, Consecuencias: "paquete de Arch"). Suma CMake y
  GoogleTest a la Decisión 5 del ADR-0006. Lo demás de los tres sigue igual

## Contexto y problema

El ADR-0035 decidió que la CD compila y prueba en dos imágenes fijadas por *digest*: el SDK de
*sniper* para Linux y llvm-mingw, con Wine, para Windows. El *spike* CD1 (#97) lo probó con el
engine real. **Compila en las dos**, pero encontró cuatro cosas que ningún ADR previó:

1. **ASan no funciona en *sniper* con GCC 14:** un programa correcto de una línea falla al
   arrancar. El ADR-0035 pide ahí los tests de `debug`, y `debug` lleva ASan (ADR-0006).
2. **Los tests de Vulkan no pueden correr dentro de *sniper*:** su Mesa es la 20.3.5, anterior a
   Vulkan 1.3.
3. **Wine necesita una pantalla para las ventanas y Vulkan,** y su imagen no tiene *validation
   layer*.
4. **CMake y GoogleTest no vienen como los pide el proyecto.** *sniper* trae CMake 3.25.1 y
   llvm-mingw, 3.28.3; hace falta la 3.29. Ninguna trae GoogleTest 1.18.

Los presets de la CD (#108) necesitan estas respuestas. Como ya hay código, cambiar una decisión
aceptada pide un ADR nuevo (ADR-0033, Decisión 9).

**Fuera de alcance:** los avisos de `-Wnull-dereference` que GCC 14 da en `release` (los resuelve
#108), y los archivos y la memoria de Windows (#141).

## Criterios

1. **Se prueba lo que se publica:** el mismo compilador y la misma biblioteca estándar.
2. **Cada job se repite en la máquina del autor** (ADR-0029, Decisión 6).
3. **Versiones fijadas,** y sin imagen propia (ADR-0029, Decisión 1).
4. **Lo mantiene una sola persona.**
5. **Todo gratis.**

## Opciones

### 1. Los *sanitizers* en *sniper*

| Opción | A favor | En contra |
|---|---|---|
| **GCC 14 con UBSan, sin ASan** | El mismo compilador que la release. **Medido:** pasan 860 de 860 tests | Un error de memoria que solo aparezca con GCC 14 no se detecta |
| **Clang 19 con ASan y UBSan** | **Medido** en dos programas chicos: el correcto pasa y el que usa memoria liberada se detecta | Los tests corren con otro compilador que la release. Es un paquete más, que sale del archivo histórico de Debian 11, y enlazar con la `libstdc++` de GCC 14 pide pasarle las rutas a mano |
| **Ninguno,** como en Windows | Lo más simple | Se pierde UBSan, que sí funciona |

### 2. Los tests de ventanas y Vulkan de Linux

| Opción | A favor | En contra |
|---|---|---|
| **Compilar en *sniper* y correr en el contenedor de la CI** | El mismo binario, con un driver actual. **Medido** en un Arch al día: pasan 273 de 273 | Dos contenedores, con el repo montado en la misma ruta |
| **Un Mesa nuevo dentro de *sniper*** | Un solo contenedor | Hay que compilarlo y mantenerlo |
| **No correrlos en la CD** | Nada que mantener | El código de Vulkan compilado con GCC 14 queda sin probar |

### 3. Los tests bajo Wine

| Opción | A favor | En contra |
|---|---|---|
| **Todos, con una pantalla virtual (Xvfb), salvo los que piden la *validation layer*** | También prueba las ventanas y Vulkan en Windows | Un programa más en el job |
| **Un Wine más nuevo, sin pantalla** | Wine 11 crea superficies de Vulkan sin pantalla (`VK_EXT_headless_surface`) | La imagen trae Wine 9.0: habría que sumar otro repositorio y fijar su versión. Sin medir |
| **Solo los tests sin ventanas ni Vulkan** | Lo más simple | Lo que más cambia entre Linux y Windows queda sin probar |

### 4. CMake

| Opción | A favor | En contra |
|---|---|---|
| **El binario oficial de Kitware,** con versión y `sha256` fijos | El mismo en las dos imágenes, y se instala igual que Blender. **Medido** en las dos | La versión se sube a mano |
| **Bajar el mínimo a 3.25** | No se instala nada | Se pierde `CMAKE_LINKER_TYPE`, que llegó en la 3.29 y elige `lld` en los presets |

### 5. GoogleTest

| Opción | A favor | En contra |
|---|---|---|
| **Una opción, `MZ_VENDOR_GTEST`,** apagada por defecto y encendida en la CD | Igual que SDL3. El desarrollo y la CI no cambian. **Medido** en las dos imágenes | Dos caminos que mantener |
| **`FetchContent` siempre** | Un solo camino | Cada build nuevo lo descarga y lo compila |

## Investigación

Las versiones, los tiempos y cada falla están en el
[informe del *spike*](https://github.com/clemgrass/MedievalZombies/issues/97#issuecomment-8262665874).

- **Por qué falla ASan.** El SDK solo trae la versión estática de la biblioteca de ASan de GCC
  14. El programa se corta con "ASan runtime does not come first in initial library list" y, con
  ese chequeo apagado, con un *segfault*. No encontré la causa de fondo.
- **Steam tampoco usa el Mesa de *sniper*.** Según la documentación de Valve, su contenedor
  combina las bibliotecas del *runtime* con los drivers gráficos del sistema del jugador. Correr
  el binario contra el driver de otro sistema es lo que pasa en la máquina de un jugador.
- **Ubuntu 24.04 no sirve para los tests de Vulkan:** fallan 104 de 273, porque su *validation
  layer* (1.3.275) no trae `VK_EXT_layer_settings`.
- **Bajo Wine pasan 1103 de 1127 tests.** De las 24 fallas, 7 son por la *validation layer* que
  falta. Las otras 17 son de tests que suponen Linux o el driver sin pantalla de SDL, de
  diferencias reales de Windows, y una es un *timeout* intermitente sin causa conocida.
- **GoogleTest recomienda compilarlo como parte del proyecto** cuando se busca algo más robusto
  que el paquete instalado: así comparte las banderas y el compilador.

**Un dato del ADR-0035 que no era exacto.** Dice que *sniper* no tiene un Clang moderno ni `lld`.
No vienen instalados, pero los repositorios de la imagen ofrecen Clang 19 y `lld` 19. **La
decisión no cambia:** la release se compila con GCC 14, que es el compilador moderno que trae el
SDK y el que se midió arrancando en cuatro distros.

## Decisión

Pruebo con el mismo compilador y la misma biblioteca estándar con los que publico; el ejecutable
final lo cubre la prueba de humo (ADR-0035). Cuando la imagen que compila no puede correr un test,
muevo el test y no el compilador. Lo que falta en las imágenes entra con una versión fija, como ya
hago con Blender y con SDL3.

| # | Qué | Elección |
|---|---|---|
| 1 | *Sanitizers* en *sniper* | **GCC 14 con UBSan y sin ASan.** Los tests que dependen de ASan llevan su propia etiqueta de CTest, `asan`, además de `sanitizer`, y *sniper* excluye solo esa: el test que comprueba que UBSan está encendido sí corre. ASan sigue en la CI, con Clang y con GCC, en cada PR |
| 2 | Ventanas y Vulkan de Linux | **Se compilan en *sniper* y se corren en el contenedor de la CI** (Arch con la fecha del snapshot), con lavapipe y la *validation layer*. Es el mismo ejecutable: no se recompila. El resto de los tests de C++ corre en *sniper* |
| 3 | Tests bajo Wine | **Todos los tests de C++, con Xvfb,** instalado en el job desde los paquetes de la imagen, como Wine y lavapipe. **Se excluyen por etiqueta** los que dependen de un *sanitizer* (`sanitizer`) y los que piden la *validation layer*. `cooker_file_test.cpp` no se compila para Windows: usa `setrlimit`, y el cocinador solo corre en Linux. Los demás bloquean |
| 4 | CMake en las imágenes de la CD | **El binario oficial de Kitware, con su versión y su `sha256` en el repo.** El mínimo del proyecto sigue en 3.29 |
| 5 | GoogleTest | **`MZ_VENDOR_GTEST`:** apagada, usa el paquete del sistema; encendida, baja la versión fijada con `FetchContent`. La encienden los presets de la CD. **Un build sin tests no pide GoogleTest** (`BUILD_TESTING=OFF`) |

**Lo que queda fuera de la CD:**

- **Las comparaciones contra un hash guardado,** como ya decía el ADR-0035 (Decisión 9), con una
  excepción que se decidió en el PR #213: `StateHashLevelsTest` sí corre en las dos imágenes. Usa
  solo operaciones que IEEE 754 fija bit a bit, y no depende de la glibc.
- **Los tests del build, de las herramientas y de los assets** (etiquetas `cmake`, `tooling` y
  `assets`) son de la CI: piden Blender, `glslc` o `clang-tidy`, que las imágenes de la CD no
  tienen.

## Consecuencias

**Se gana:**

- Los tests de Linux prueban el mismo compilador y la misma `libstdc++` que la release.
- El código de Vulkan compilado con GCC 14 se prueba con un driver actual y con validación.
- Las ventanas y Vulkan también se prueban en el `.exe`.

**Se sacrifica:**

- **Un error de memoria que solo aparezca con GCC 14 o en Windows no lo detecta ASan.** La CI lo
  busca en el mismo código, con otros dos compiladores.
- **Los tests de Linux se reparten en dos contenedores,** y el repo tiene que estar en la misma
  ruta en los dos.
- **Bajo Wine nadie valida las llamadas a Vulkan.** El código que las hace es el mismo que se
  valida en Linux.
- **Dos versiones más que subir a mano:** CMake y GoogleTest.
- **Con UBSan en todo el build, GoogleTest necesita `-fno-sanitize=vptr`:** se compila con RTTI y
  los tests no, y ese chequeo los confunde.

**Quién lo construye:**

| Ticket | Qué le toca |
|---|---|
| CD3 (#108) | Los presets de *sniper* y de Windows, `MZ_VENDOR_GTEST`, `BUILD_TESTING=OFF` en `release`, la instalación de CMake y la etiqueta `asan` |
| CD2 (#141) | Compilar el engine para Windows con los presets de CD3, la etiqueta de los tests que piden la *validation layer* y las 17 fallas restantes bajo Wine, incluida la causa del *timeout* |
| CD6.1 (#145) | El reparto entre los dos contenedores, Xvfb en el job, y confirmar que los tests de Vulkan pasan con la fecha del snapshot: el *spike* los corrió en un Arch al día |

**Queda abierto:** si la imagen de llvm-mingw pasa a traer un Wine con superficies sin pantalla,
Xvfb se puede sacar.

## Cómo lo defiendo

**¿Publicas un binario que nunca pasó por ASan?**
El binario no, el código sí. ASan corre en cada PR con Clang y con GCC. En *sniper* no funciona
con el compilador de la release, y cambiar de compilador para tenerlo sería probar otra cosa. Ahí
me quedo con UBSan y con los mismos tests.

**¿Por qué no usas Clang 19 en *sniper*, si con él ASan funciona?**
Porque la CI ya hace esa prueba con un Clang más nuevo. Lo que solo puede probar la CD es el
código que genera GCC 14 con su `libstdc++`, que es lo que recibe el jugador.

**Si compilas en *sniper* y corres en Arch, ¿qué estás probando?**
El mismo ejecutable, con un driver que soporta lo que el juego pide. Es lo que le pasa a un
jugador: el binario sale de *sniper* y el driver lo pone su sistema.

**¿Por qué no armas una imagen con todo instalado?**
Porque tendría que mantenerla y publicarla, y el ADR-0029 ya lo descartó. Son un archivo de CMake
con su `sha256` y unos paquetes de la misma imagen.

**¿Excluir tests bajo Wine no es esconder fallas?**
Se excluyen los que necesitan algo que ahí no existe, como un *sanitizer* o la *validation layer*,
y los que comparan contra un hash de mi glibc. Todos corren en la CI. Los que fallan porque
Windows se comporta distinto se arreglan, y bloquean.

## Referencias

- Informe del *spike* CD1 (#97):
  <https://github.com/clemgrass/MedievalZombies/issues/97#issuecomment-8262665874>
- Valve, *Steam Runtime: container runtime*:
  <https://gitlab.steamos.cloud/steamrt/steam-runtime-tools/-/blob/main/docs/container-runtime.md>
- Wine, *win32u: Use VK_EXT_headless_surface for nulldrv surface* (MR 7412, 2025-02-25):
  <https://gitlab.winehq.org/wine/wine/-/merge_requests/7412>
- GoogleTest 1.18, *Incorporating Into An Existing CMake Project*:
  <https://github.com/google/googletest/blob/v1.18.0/googletest/README.md>
- CMake, *CMAKE_LINKER_TYPE* (desde la 3.29):
  <https://cmake.org/cmake/help/latest/variable/CMAKE_LINKER_TYPE.html>
- Kitware, descargas de CMake, con sus `sha256` firmados: <https://cmake.org/download/>
