# MedievalZombies

Videojuego 3D sobre un apocalipsis zombie en la época medieval, con engine propio,
escrito en C++20 (ADR-0003).

> **Estado actual:** milestone M3 (esqueleto andante). M0, M1 y M2 están cerrados:
> todas las decisiones de sistemas están en ADRs. El código empezó con F1 (#91). Desde
> su merge, cambiar la decisión de un ADR aceptado exige un ADR nuevo (ADR-0033,
> Decisión 9).
> El orden en que se construye está en `docs/plans/roadmap.md` (ADR-0033).

## El juego

- **Premisa:** una protagonista tiene que rescatar a una princesa que quedó atrapada en
  medio de un apocalipsis zombie medieval.
- **Enemigos:** zombies variados: campesinos, con armadura, etc.
- **Feature estrella:** el tajo de espada **corta de verdad la malla del zombie en
  tiempo real** (mesh slicing dinámico). Es la pieza técnica más importante del proyecto.

## Por qué existe este proyecto

1. **Portafolio para postular a estudios grandes de videojuegos** como programador de
   engine, gráficos o gameplay.
2. **Postulación a posgrado:** pensado para el M.Sc. Informatics: Games Engineering de la
   TUM (Technical University of Munich) y posibles doctorados después.
3. **Aprender de verdad.** El autor tiene que poder pararse frente a un evaluador y
   explicar cada decisión de diseño y cómo funciona cada sistema. **Aprender pesa más
   que ir rápido.**

## Restricciones

- **Plataforma principal de desarrollo:** Linux.
- **"Desde cero" con criterio:** se acepta una capa mínima para ventana e input (tipo
  SDL3 o GLFW) y una API gráfica (tipo OpenGL o Vulkan). El renderer, la física, la
  animación, el corte de mallas y el gameplay son propios. Cada dependencia externa
  necesita un ADR que la justifique. La regla: el rendimiento tiene que depender de
  decisiones que el autor entienda y controle.
- **Todo gratis:** herramientas, servicios y librerías sin costo.
- **Sin fecha límite:** proyecto personal, sin prisa.
- **Idioma:** la colaboración y los docs van en español.

## Cómo trabajamos (reglas para Claude)

- **Enseñar, no solo hacer.** Explica el *por qué* de cada decisión y técnica, con
  referencias (papers, libros, charlas GDC/SIGGRAPH, documentación oficial).
- **Ninguna decisión grande sin ADR.** Cada decisión técnica importante se investiga
  a fondo (opciones, trade-offs, fuentes) y queda registrada como ADR. No se decide en
  la conversación sin dejarlo escrito.
- **Las áreas grandes llevan su propia carpeta** (por ejemplo `docs/graphics/`), con
  varios ADRs y notas de investigación, en vez de un solo documento.
- **Los ADRs hablan de la audiencia en términos genéricos.** No nombran la universidad
  objetivo ni usan etiquetas de tipo de empresa ("AAA"). Se escribe "la industria",
  "estudios grandes" o "programas de posgrado en ingeniería de videojuegos".
- **El autor decide.** Claude recomienda con fundamentos, pero la decisión final es
  del autor.
- **Trabajo en piezas chicas.** Los trabajos gigantes (como el renderer) se parten en
  tickets pequeños y realizables.
- **Ritmo pausado.** No adelantarse a implementar ni saltarse aprobaciones.
- **Trabajo colaborativo (ADR-0014, ADR-0037 y ADR-0038).** El autor da las ideas macro de
  cada sistema, revisa todo el código y es responsable de entender el sistema completo.
  Claude escribe todo el código (núcleo, periférico y tests), además de investigar,
  proponer y explicar.
  - **Los puntos de decisión se resuelven antes del código.** Claude los junta en la
    propuesta de diseño, cada uno con sus alternativas, lo que cuestan, dónde pueden
    fallar y su recomendación. El autor elige, y Claude escribe todo. Si aparece uno nuevo
    al escribir, se le presenta igual. Nunca quedan marcas `TODO(human)` ni se le pide al
    autor que escriba código, aunque lo pida un *output style*. Lo decidido va en el PR,
    en "Decisiones del autor".
  - **Modo dirigido** (`modo:dirigido`): para los sistemas grandes (renderer, corte de
    mallas, física, animación, IA). El autor explica primero el flujo y lo que quiere, y
    la propuesta de Claude sale de ahí, señalando dónde la idea puede fallar.
  - **Modo propuesto** (`modo:propuesto`): para lo periférico. Claude propone el diseño
    desde el principio, y el autor lo cuestiona y lo aprueba.
  - **Nada entra a `main` sin la revisión del autor.** Claude explica lo suficiente para
    que el autor pueda revisarlo y defenderlo. Los commits con código de Claude llevan
    `Co-Authored-By: Claude`.
  - **Lo que se juega o se ve, el autor lo prueba a mano antes del merge (ADR-0038):** lo
    visual, el gameplay y el sonido. Claude escribe la prueba en el PR, en "Prueba a mano":
    el comando, qué probar y qué se debería notar. Sin la confirmación del autor no hay
    merge.
  - **"Qué debo poder explicar" es una guía de estudio** que el autor recorre a su ritmo
    (ADR-0038). No frena el merge ni la tarea siguiente, y Claude no le toma examen.
  - En TDD (ADR-0011), Claude escribe primero el test que falla, a partir de la
    especificación acordada con el autor, y después la implementación.
- **Antes de cada PR corre la auditoría contra los ADRs** (skill `/auditoria-adr`, en
  `.claude/skills/auditoria-adr/`). Sus hallazgos se revisan juntos: se corrigen, se
  ignoran o quedan como `deuda-técnica`.

## Estructura del repositorio

Monorepo público: `github.com/clemgrass/MedievalZombies`. Por ahora existen:

- `README.md`: presentación pública del juego y del engine, sin el proceso, y cómo
  compilar;
- `README.en.md`: la traducción al inglés de `README.md`. Si cambias `README.md`,
  actualiza `README.en.md`;
- `engine/`: un módulo por carpeta (`platform`, `core`, `gpu` y los sistemas), cada uno
  un target de CMake con su capa (ADR-0012);
- `game/`: el juego. `simulation/` es una biblioteca con lo que pasa en cada paso, sin ventana ni
  GPU: la enlazan el ejecutable y `tests/game`. `src/` es el ejecutable: el loop, los modelos y lo
  que se dibuja;
- `assets/`: los modelos del juego, solo la fuente (`.blend`, ADR-0017). El build los cocina a
  la misma ruta dentro del build. Hoy, los dos de M3 en `models/`: `training_post.blend` (lo
  que se corta) y `room.blend` (la sala);
- `shaders/`: los shaders en GLSL (ADR-0006). El build los compila a `.spv` en la misma ruta
  dentro del build. Hoy, `mesh.vert` y `mesh.frag` (las mallas estáticas, con una luz mínima), que
  es lo que dibuja el juego, y `fullscreen.vert` (un triángulo que cubre la imagen) y
  `checkerboard.frag` (el patrón para revisar el escalado), que solo usan los tests. Hasta que los
  lea el cargador (#195), los del juego van dentro del ejecutable, con `mz_embed_shaders`;
- `tests/`: las pruebas (ADR-0011): un ejecutable de GoogleTest por módulo
  (`mz_add_test_suite`, en `cmake/mz_testing.cmake`), `support/` (el `main`, el
  generador de los tests de propiedades, el chequeo de los ejemplos de los diagramas, la
  lectura de los assets cocinados, el `operator new` que cuenta y lo que los tests le preguntan
  a cada sistema operativo),
  `game/` (la simulación del juego sin ventana, desde los eventos del teclado),
  `core/` suma cuatro ejecutables chicos, uno por nivel de `-O0` a `-O3`, que comparan el hash del
  estado (`mz/core/state_hash.h`) contra uno guardado,
  `regression/` (los bugs, flujo *xfail*),
  `toolchain/` (los *sanitizers* y los *death tests*), `tools/` (el cocinador de assets:
  su biblioteca sobre los `.gltf` chicos de `fixtures/`, que genera `make_gltf.py`, y la
  cadena `.blend` → `.glb` → `.mzasset` con su cubo de prueba), y los casos del build y
  de las herramientas de análisis estático. Los mismos tests corren en Windows, bajo Wine: los
  `*_linux_test.cpp` prueban algo que ahí no existe, y los `*_windows_test.cpp`, al revés (guía:
  `docs/process/testing.md`);
- `cmake/`, `CMakeLists.txt` y `CMakePresets.json`: el build (ADR-0006), con
  `mz_add_module` y la regla de capas (un ejecutable también puede enlazar bibliotecas de su
  capa, ADR-0040; más la capa `tool`, fuera de la pila: una
  herramienta enlaza solo `core`, y nada del engine ni del juego enlaza una herramienta),
  `mz_cook_blend` (`cmake/mz_cook.cmake`), que exporta cada `.blend` a `.glb` con el
  Blender fijado (`cmake/mz_blender.cmake`, que lo verifica al configurar) y lo cocina a
  `.mzasset` con `mz_cook` (ADR-0017), y `mz_compile_shaders` (`cmake/mz_shaders.cmake`),
  que compila cada shader con `glslc` y en `debug` lo valida con `spirv-val`, junto a
  `mz_embed_shaders`, que mete los compilados en el ejecutable, y `cmake/mz_tracy.cmake`, que
  baja el cliente de Tracy en `relwithdebinfo` (ADR-0021). `cmake/mz_package.cmake` arma el
  paquete con los recursos cocinados (`mz_package`, con `mz_pack`) y lo mete en la sección
  `.mzpak` de un ejecutable (`mz_embed_package`): en `release`, en el juego, que así es un solo
  archivo (ADR-0028, ADR-0042). Lo encuentra `mz/platform/embedded_package.h`. Tres piezas son
  para los presets `cd-*`: `MZ_COOKED_DIR` (`cmake/mz_cooked.cmake`) copia los modelos, el
  paquete y los shaders que ya cocinó otro build, sin Blender ni `glslc`; `mz_distribute`
  (`cmake/mz_distribution.cmake`) separa los símbolos del ejecutable; y
  `cmake/toolchains/llvm-mingw.cmake` compila para Windows. Las funciones se anotan con
  `MZ_ZONE` y `MZ_TRACE_ONLY`, de `mz/core/zone.h` (guía: `docs/process/profiling.md`). Los
  valores que se ajustan jugando son CVars (`MZ_CVAR`, de `mz/core/cvar.h`): se declaran en el
  módulo que las usa, se cambian con `--cvar nombre=valor` y en `release` son constantes;
- `docs/`: ADRs, investigación, specs, planes, guías y diagramas técnicos (ADR-0030);
- `.github/`: formularios de issue, plantilla de PR y el workflow de la CI
  (`workflows/ci.yml`, con el agregador `ci-ok`);
- `.claude/`: skills y agentes de Claude Code, como la auditoría `/auditoria-adr`;
- `tools/`: scripts del repo. `tools/ci/` tiene un script por job de la CI (ADR-0029):
  formato, subconjunto de C++ (ADR-0009), `clang-tidy`, `reuse`, `actionlint`,
  `build.sh <preset>` (la segunda etapa: los *workflow presets* `debug`, `debug-gcc`,
  `relwithdebinfo` y `release`), `coverage.sh` (la meta del 100 %, con las carpetas en
  `tests/CMakeLists.txt`), `blender.sh` (el Blender fijado corre y es su versión),
  `zones.sh` (las zonas de Tracy en los binarios, y que en `release` no queden ni ellas ni el
  registro de CVars; lo corre `build.sh`), y `lint.sh`, que
  corre los tres primeros en la máquina. También el pin de Blender (`blender-version`:
  versión y `sha256`) y `install-blender.sh`, que lo instala desde el tarball oficial en la
  CI y en la máquina, con caché. También la fecha del snapshot del Arch Linux Archive
  (`archive-date`), las listas de paquetes, `install.sh` (instala en el contenedor),
  `run.sh <job>` (corre un job en local, en el mismo contenedor) y `compare-toolchain.sh`.
  Guía: `docs/process/ci.md`. `tools/cd/` tiene los builds de la CD (ADR-0035, ADR-0041):
  `build.sh <preset>` corre `cd-linux`, `cd-linux-debug`, `cd-windows` o `cd-windows-debug` (los
  tests bajo Wine, con `with-wine.sh`) en su imagen fijada (`images`), con el CMake de
  `cmake-version`, y revisa lo que sale; `reproducible.sh` compila las dos releases dos veces y
  compara los bytes. Guía: `docs/process/cd.md`.
  `install-hooks.sh` instala el hook de formato. Las reglas viven en la raíz: `.clang-format`, `.clang-tidy` y `.editorconfig` (ADR-0013). `tools/sanitizers/` tiene
  la lista de supresiones de LSan para fugas de terceros, que va compilada dentro de cada
  ejecutable de `debug` (guía: `docs/process/testing.md`). `tools/blender/` tiene los
  scripts que corren dentro de Blender: `export_glb.py`, que usa el build, y
  `make_m3_assets.py`, que generó los modelos de M3 y el build no corre. `tools/cooker/` es el
  cocinador de assets (capa `tool`): la biblioteca `tools_cooker` (lee el glTF con
  cgltf, lo valida, pasa los ejes a los del engine, calcula el índice soldado y las
  cáscaras para el corte, falla si alguna no es cerrada y *manifold*, y escribe el asset de
  forma atómica) y el ejecutable `mz_cook`, que solo la llama. Ahí también están
  `tools_packer` y `mz_pack`, que juntan los recursos ya cocinados en el paquete; van aparte
  para que cambiarlos no recocine los modelos. `tools/third_party/` tiene
  las dependencias de las herramientas copiadas en el repo, con su licencia (hoy, cgltf
  1.15);
- `LICENSE`, `LICENSES/`, `REUSE.toml` y `CREDITS.md`: licencias (ADR-0019).

La spec de la base del proyecto define la estructura de `docs/`, el formato de ADR, el
sistema de tickets (GitHub Issues + Projects) y el orden de los primeros ADRs:
`docs/specs/2026-10-18-base-del-proyecto-design.md`.

## Tickets

- **Tablero:** GitHub Project #1, `MedievalZombies` (público):
  <https://github.com/users/clemgrass/projects/1>
- **Bugs:** GitHub Project #2, `MedievalZombies – Bug hunting` (público), aparte del
  tablero de features: <https://github.com/users/clemgrass/projects/2>. Cada bug con
  test sigue el flujo xfail del ADR-0011 (`WILL_FAIL` hasta el arreglo).
- **Guía completa** (labels, campos, Listo/Hecho, bugs, comandos): `docs/process/tickets.md`.
  Convenciones git: `docs/process/git.md`.
- **Claude usa solo `gh`**, nunca el MCP de GitHub:
  - `gh issue view|list|create|edit` (`--parent N` para sub-issues);
  - `gh project item-list 1 --owner clemgrass`;
  - `gh project item-edit 1 --owner clemgrass --url <issue> --field Status --value "<estado>"`.
- **Al crear issues con `gh`**, los labels del formulario **no** se aplican solos (solo
  los pone la web). Siempre pasar `--label "tipo:…"`, más `área:` y `--milestone`
  cuando apliquen, y un `--body` con las mismas secciones del formulario
  correspondiente en `.github/ISSUE_TEMPLATE/`.
- **Claude solo crea issues con aprobación del autor.** Antes de trabajar, lee el
  ticket y respeta su label `modo:`.
- **Tareas de código (ADR-0033):** cada una es un átomo, sin épicas. Al abrir un
  milestone, Claude parte sus filas del roadmap en átomos y propone el lote; con la
  aprobación, los crea con `--milestone`, `--blocked-by` y la sección "ADRs", y anota
  cada número de issue en `docs/plans/roadmap.md`.
- **Nunca se trabaja directo en `main`:** siempre rama y PR. El *ruleset* "Proteger
  main" lo exige.
- `gh issue list --label` usa el índice de búsqueda: un issue recién creado puede
  tardar unos segundos en aparecer.

## Herramientas de aprendizaje disponibles

- Output style **Explanatory** de Claude Code (`/output-style explanatory`): Claude explica
  el porqué de lo que escribe, sin pedirle código al autor. El estilo *Learning* no se usa
  (ADR-0037).
- MCP **context7**: documentación actualizada de librerías y APIs.
