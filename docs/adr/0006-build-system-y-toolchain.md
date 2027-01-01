# ADR-0006: Build system y toolchain

- **Estado:** Aceptado
- **Fecha:** 2026-10-18
- **Ticket:** #10
- **Reemplaza / Reemplazado por:** una parte de la Decisión 7 (en *sniper*, `debug` corre
  con UBSan y sin ASan), por el ADR-0041, que también suma a la Decisión 5 de dónde salen CMake
  y GoogleTest en la CD. Y qué lleva el paquete de Release (suma los shaders compilados), por el
  ADR-0042
- **Fe de erratas:** 2026-10-28 (#43): el ADR-0021 agrega dos cosas a los presets.
  RelWithDebInfo se compila con `-fno-omit-frame-pointer`, para que `perf` arme las pilas
  con *frame pointers*. Y cada preset fija en `CMakePresets.json` qué herramientas de
  depuración compila, con una macro por herramienta. Además, Dear ImGui y Tracy entran
  con `FetchContent` y una versión fijada, solo en Debug y RelWithDebInfo. Se corrige en
  las Decisiones 5 y 7.
- **Fe de erratas:** 2026-11-01 (#38): el ADR-0024 suma las dependencias del audio.
  stb_vorbis entra copiado en el repo, en el juego; libvorbis y libogg, como paquetes
  del sistema, solo en el cocinador; dr_flac, copiado en `tools/third_party/`, solo en
  el cocinador. Se completa también la lista con las del cocinador del ADR-0017 (cgltf y
  stb_image, copiadas en `tools/third_party/`). Se corrige en la Decisión 5.
- **Fe de erratas:** 2026-11-02 (#40): el ADR-0026 suma `stb_truetype`, copiado en
  `tools/third_party/`, solo en el cocinador, para rasterizar las fuentes. Se corrige en
  la Decisión 5.
- **Fe de erratas:** 2026-11-03 (#42): el ADR-0028 mete los assets dentro del
  ejecutable en Release. **El preset `release` enlaza el paquete cocinado** (el mundo, el
  global, las zonas, el binario de arranque y el de la música) en una sección propia del
  ejecutable, con `.incbin` en un archivo
  de ensamblador que CMake regenera cuando cambia el paquete. Medido: enlazar 227 MB
  tarda 3,7 s. Los presets de desarrollo (`debug` y `relwithdebinfo`) no lo enlazan:
  leen los archivos sueltos de la carpeta de lo cocinado. Se corrige en Consecuencias.
- **Fe de erratas:** 2026-11-09 (#82): el ADR-0035 decide la CD y **suma Windows**.
  **Windows se compila cruzando desde Linux con llvm-mingw** (Clang, `lld`, libc++ y
  UCRT), con un *toolchain file* de CMake y `-static`. **La Release de Linux se compila
  en el SDK de *sniper*, con GCC 14 y el `ld` de binutils** (el SDK no trae `lld`), y
  `libstdc++` y `libgcc` estáticas. **Los builds
  de la CD usan SDL3 estática** (la copia fijada de `MZ_VENDOR_SDL3`), y llevan
  `-ffile-prefix-map` en las banderas del preset (para que alcance a las dependencias) y
  `SOURCE_DATE_EPOCH`. **Vulkan:** los headers en una versión fijada, y **el loader se
  carga en runtime** a través de SDL3 (`SDL_Vulkan_GetVkGetInstanceProcAddr`), sin
  enlazar `libvulkan` ni `vulkan-1.dll`. Se corrige en las Decisiones 3 y 5 y en
  Consecuencias.

## Contexto y problema

Ya está decidido que el engine se escribe en **C++20** (ADR-0003), con **SDL3**
(ADR-0004) y **Vulkan 1.3** con shaders en GLSL compilados a SPIR-V (ADR-0005). Falta
decidir **cómo se compila** todo eso. Este ADR agrupa varias subdecisiones chicas que
dependen unas de otras:

1. el build system;
2. el generador (el programa que realmente ejecuta la compilación);
3. el compilador y el linker;
4. módulos de C++20 o headers tradicionales;
5. cómo entran las dependencias (SDL3 y Vulkan) al build;
6. el compilador de shaders;
7. las configuraciones de build (debug, release) y los sanitizers.

**Herramientas ya instaladas en la máquina de desarrollo:**

- CMake 4.4, Ninja, Meson;
- GCC 16.2, Clang 22.1, `ld.lld`;
- `clang-format`, `clang-tidy`, `clangd`, GDB;
- `glslangValidator` (glslang 1.4.357), `glslc` (shaderc 2026.3), `spirv-val`.

No están instalados Premake, xmake, mold, ccache, LLDB, Valgrind, perf ni RenderDoc.
Tampoco `vulkan-headers` ni `vulkan-validation-layers`, que van a hacer falta antes del
primer código Vulkan.

## Criterios

1. **Estándar de la industria:** que lo que se aprende sirva en otros proyectos.
2. **Integración con herramientas:** `clangd` (autocompletado en el editor),
   `clang-tidy`, depuradores y, más adelante, CI.
3. **Reproducibilidad:** que el proyecto compile igual en otra máquina y en el futuro.
4. **Velocidad de compilación** en el ciclo de editar → compilar → probar.
5. **Simplicidad** para una sola persona.
6. **Detección temprana de errores de memoria** (ligado al ADR-0010).

## Opciones

### 1. Build system

| Opción | A favor | En contra |
|---|---|---|
| **CMake** | Es el estándar de facto en C++. SDL3, Vulkan y casi toda biblioteca lo soportan nativamente. Tiene *presets* y genera `compile_commands.json` para `clangd`. Funciona con Ninja | Su lenguaje de scripting es engorroso, y hay mucho CMake "antiguo" en internet que enseña malas prácticas |
| **Meson** | Su sintaxis es limpia y legible, es rápido con Ninja y lo usan Mesa y GNOME | Es menos común en la industria de videojuegos, y algunas bibliotecas solo lo soportan vía CMake |
| **Premake** | Históricamente usado en gamedev, se escribe en Lua y genera proyectos para Visual Studio | No está instalado, su versión 5 lleva años en beta, y en Linux genera Makefiles, más lentos que Ninja |

### 2. Generador

**Ninja** frente a Make. La propia documentación de Meson muestra que los builds con
Ninja son más rápidos que los basados en Make, más de un 20 % en su comparación con
CMake. Además, `import std` de C++20 solo funciona con Ninja.

### 3. Compilador y linker

| Opción | A favor | En contra |
|---|---|---|
| **Clang como principal, GCC como secundario** | Mensajes de error claros, y el mismo frontend que `clangd` y `clang-tidy`. Compilar con dos compiladores atrapa código no portable | Hay que mantener dos configuraciones |
| **Solo GCC** | Es el compilador por defecto del sistema | Las herramientas de Clang (`clang-tidy`, `clangd`) analizan con otro frontend |
| **Solo Clang** | Una sola configuración | No se detecta el código que solo compila por particularidades de Clang |

**Linker:** `ld.lld` ya está instalado y es mucho más rápido que el `ld` clásico.
`mold` es todavía más rápido, pero no está instalado.

### 4. Módulos de C++20 o headers

CMake escanea módulos con GCC 14+ y Clang 16+, pero `import std` sigue siendo
**experimental** (requiere una bandera experimental y solo funciona con Ninja). Ver el
ADR-0003.

- **Headers tradicionales (`#pragma once`):** son universales, funcionan con todas las
  herramientas, y es lo que se encuentra en la mayoría de los engines.
- **Módulos:** compilan más rápido a largo plazo y aíslan mejor, pero hoy dan
  problemas en `clangd`, en `clang-tidy` y en algunos sistemas.

### 5. Dependencias (SDL3 y Vulkan)

La documentación oficial de SDL3 (`README-cmake`) presenta las dos formas como
válidas, e incluso sugiere una opción de CMake para elegir entre ellas:

| Opción | A favor | En contra |
|---|---|---|
| **Paquete del sistema** (`find_package`) | Es lo más simple, no aumenta el tamaño del repo, y Arch tiene versiones recientes | Cada máquina puede tener otra versión. En Windows no hay "paquete del sistema" |
| **Copia dentro del repo** (submódulo de git o `FetchContent` con versión fijada) | Es reproducible: todos compilan exactamente la misma versión, y funciona igual en Windows | La primera compilación es más lenta y hay que actualizar la versión a mano |
| **Opción de CMake para elegir** | Lo mejor de las dos: el sistema en desarrollo y la versión fijada para reproducibilidad | Hay dos caminos que mantener |

**Vulkan** es distinto: el *loader* y los *headers* son parte del sistema o del SDK.
Lo normal es usar siempre `find_package(Vulkan)`.

### 6. Compilador de shaders

| Opción | A favor | En contra |
|---|---|---|
| **`glslc` (shaderc)** | Usa banderas al estilo GCC/Clang (`-O`, `-MD` para dependencias), fácil de integrar al build. Soporta `#include` | Es un wrapper de glslang, una capa más |
| **`glslangValidator`** | Es el compilador de referencia de Khronos y da control más fino | Su interfaz de línea de comandos es menos amigable para el build |
| **Slang** | Lenguaje moderno con módulos y genéricos. Khronos lo adoptó | No está instalado, y es otro lenguaje que aprender, encima de Vulkan |

Los dos primeros ya están instalados, igual que `spirv-val` para validar el SPIR-V
generado.

### 7. Configuraciones y sanitizers

- **Debug:** sin optimizar, con símbolos, **AddressSanitizer + UndefinedBehaviorSanitizer**
  y validation layers de Vulkan.
- **RelWithDebInfo:** optimizado, con símbolos, para perfilar.
- **Release:** optimizado, sin validation layers.
- **CMake Presets** (`CMakePresets.json`) para que cada configuración se active con un
  solo comando (`cmake --preset debug`).

## Investigación

- **CMake** es la opción que más se repite en el ecosistema: SDL3 documenta su
  integración por CMake en `README-cmake`, Vulkan tiene `find_package(Vulkan)`
  oficial, y `FetchContent` está en CMake desde la 3.11. La crítica más común es su
  lenguaje, que se mitiga usando solo **CMake moderno**, basado en *targets*
  (`target_link_libraries`, `target_compile_options`) en vez de variables globales.
- **Meson** documenta comparaciones de rendimiento donde los builds con Ninja (Meson y
  CMake+Ninja) son los más rápidos. La diferencia entre Meson y CMake+Ninja es mínima.
- **shaderc y glslang:** shaderc envuelve a glslang y a SPIRV-Tools, con una interfaz
  pensada para integrarse a build systems. glslang es el frontend de referencia de
  Khronos.
- **Módulos:** ver la investigación del ADR-0003. El soporte existe, pero `import std`
  todavía es experimental en CMake.

## Decisión

| # | Subdecisión | Elección |
|---|---|---|
| 1 | Build system | **CMake**, solo CMake moderno basado en *targets* |
| 2 | Generador | **Ninja** |
| 3 | Compilador y linker | **Clang** como principal, **GCC** como secundario, linker **`lld`**. Excepción (fe de erratas, ADR-0035): la Release de Linux de la CD enlaza con el `ld` de binutils del SDK de *sniper*, que no trae `lld` |
| 4 | Módulos o headers | **Headers con `#pragma once`.** Los módulos se reevalúan cuando `import std` deje de ser experimental |
| 5 | Dependencias | **SDL3:** opción de CMake para elegir entre el paquete del sistema (por defecto) y una copia con versión fijada vía `FetchContent`; **los builds de la CD usan la copia, estática** (ADR-0035). **Vulkan:** **headers en una versión fijada; el loader se carga en runtime a través de SDL3, sin enlazarlo** (fe de erratas, ADR-0035; decía "siempre del sistema, `find_package(Vulkan)`"). **Dear ImGui y Tracy** (ADR-0021): `FetchContent` con versión fijada, solo en Debug y RelWithDebInfo. **stb_vorbis** (ADR-0024): copiado en el repo, en el juego. **Solo en el cocinador:** cgltf, stb_image (ADR-0017), dr_flac (ADR-0024) y stb_truetype (ADR-0026), copiados en `tools/third_party/`; libvorbis y libogg (ADR-0024), paquetes del sistema |
| 6 | Compilador de shaders | **`glslc`**, con validación con `spirv-val` en Debug |
| 7 | Configuraciones | **Debug** (ASan + UBSan + validation layers), **RelWithDebInfo** (con `-fno-omit-frame-pointer`, ADR-0021) y **Release**, definidas en `CMakePresets.json`. Cada preset fija qué herramientas de depuración compila (ADR-0021) |

## Consecuencias

- **Archivos de build** (`CMakeLists.txt`, `CMakePresets.json`): son periféricos y
  los puede escribir Claude, con revisión del autor.
- **Opción `MZ_VENDOR_SDL3`** (apagada por defecto): cuando se enciende, CMake
  descarga SDL3 en una versión fija con `FetchContent`.
- **Paquetes del sistema necesarios** antes del primer código Vulkan:
  `vulkan-headers` y `vulkan-validation-layers`.
- **Los shaders son parte del build:** cada `.vert`/`.frag`/`.comp` se compila a
  `.spv` con `glslc`, que registra las dependencias de `#include` para recompilar solo
  lo que cambió.
- **El paquete de assets va dentro del ejecutable en Release** (ADR-0028): el preset
  `release` lo enlaza en una sección propia con `.incbin`; los presets de desarrollo
  leen los archivos sueltos.
- **Dos compiladores:** el código tiene que compilar sin warnings con Clang y con GCC.
  La CI, cuando exista, compila con los dos.
- **Las releases (ADR-0035):** la de Linux sale del SDK de *sniper* con GCC 14; la de
  Windows, de llvm-mingw cruzando desde Linux. Las dos con el runtime estático, SDL3
  estática, `-ffile-prefix-map` en las banderas del preset y `SOURCE_DATE_EPOCH`.
  `vulkan-headers` del sistema sirve en la máquina del autor; los builds de la CD usan
  los headers fijados.
- **`compile_commands.json`** se genera siempre, para que `clangd` y `clang-tidy`
  entiendan el proyecto.
- Las optimizaciones del ciclo de build (`mold`, `ccache`) quedan para cuando los
  tiempos de compilación lo justifiquen.

## Cómo lo defiendo

**CMake es famoso por ser horrible. ¿Por qué lo elegiste en vez de Meson, que es más
limpio?**
Es el estándar de la industria y, al final del día, funciona muy bien. Que sea
horrible o no depende más de cómo lo implemente yo.

**¿Por qué compilas con dos compiladores si con uno basta?**
Por rigurosidad. Compilar con dos compiladores atrapa mejor lo que se sale del
estándar completo. Con uno solo, esos problemas no aparecen hasta que se prueba el
juego en un sistema donde sí falla.

**¿Para qué sirven los sanitizers, y por qué solo en Debug?**
Ayudan a depurar en tiempo de ejecución: detectan errores que el compilador no puede
ver. Tienen un overhead alto, que el jugador no notaría como beneficio. No le son
útiles y solo le ocuparían recursos.

## Referencias

- SDL, *README-cmake*: <https://github.com/libsdl-org/SDL/blob/main/docs/README-cmake.md>
- CMake, *FetchContent*: <https://cmake.org/cmake/help/v4.3/module/FetchContent.html>
- CMake, *cmake-cxxmodules(7)*: <https://www.mankier.com/7/cmake-cxxmodules>
- Meson, *A simple comparison*: <https://mesonbuild.com/Simple-comparison.html>
- Meson, *Comparing Meson with other build systems*: <https://mesonbuild.com/Comparisons.html>
- Khronos, *What is SPIR-V*: <https://docs.vulkan.org/guide/latest/what_is_spirv.html>
- LunarG, *SPIR-V Toolchain*: <https://vulkan.lunarg.com/doc/view/latest/windows/spirv_toolchain.html>
