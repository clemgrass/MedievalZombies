# Documentación de MedievalZombies

MedievalZombies es un videojuego 3D sobre un apocalipsis zombie en la época medieval,
con engine propio. Su feature estrella es el corte de mallas en tiempo real: el tajo de
la espada corta de verdad al zombie. Aquí vive todo lo que explica **por qué** el
proyecto es como es: decisiones, investigación, diseño del juego y forma de trabajo.

El proyecto es **un trabajo colaborativo entre el autor y Claude** (un asistente de IA):
el autor da las ideas de cada sistema, revisa todo el código y es responsable de
entenderlo, y Claude escribe el código, investiga y propone. El modelo completo está en
el [ADR-0014](adr/0014-metodologia-de-desarrollo.md); cómo se toman las decisiones de
diseño antes del código, en el [ADR-0037](adr/0037-decisiones-antes-del-codigo.md); y qué
prueba el autor a mano antes de cada merge, en el
[ADR-0038](adr/0038-prueba-a-mano-antes-del-merge.md).

## Mapa

```
docs/
├── README.md        este archivo: mapa e índice de todos los ADRs
├── vision/          diseño del juego: premisa, pilares, alcance, enemigos; la historia
│                    (con spoilers) y el mapa del castillo
├── process/         cómo trabajamos: tickets, convenciones git, la CI en local, los tests
│                    y los sanitizers, y medir con Tracy
├── specs/           specs aprobadas
├── plans/           planes de implementación y el roadmap del código (documento vivo)
├── adr/             ADRs transversales y plantilla (template.md)
├── research/        notas de investigación de los ADRs transversales
├── diagramas/       diagramas técnicos transversales (el frame), la leyenda común y el
│                    diagrama teórico del proyecto (lo que eligió cada ADR)
├── core/            la base del engine (el ECS, las colas de eventos y el game loop): README,
│                    diagramas/ (sus ADRs son transversales)
├── graphics/        renderer: README, adr/, research/, diagramas/
├── slicing/         corte de mallas: README, adr/, research/, diagramas/
├── animation/       animación: README, adr/, research/
├── physics/         física: README, adr/, research/
├── gameplay/        reglas del juego (combate, desmembramiento): README, adr/, research/
├── ai/              IA de los zombies y navegación: README, adr/, research/
├── audio/           audio: README, adr/, research/
├── ui/              HUD, subtítulos, menús, texto e idiomas: README, adr/, research/
├── levels/          niveles y escenas: README, adr/, research/
├── camera/          cámara: README, adr/, research/
├── resources/       la carga de recursos: README, diagramas/ (su ADR, el 0028, es transversal)
├── input/           el input: README, diagramas/ (sus ADRs, el 0032 y el 0039, son transversales)
└── performance/     rendimiento: README y presupuestos por sistema (documento vivo)
```

Las carpetas de área nuevas se crean cuando
les toca su primer ADR y tienen la misma forma que `graphics/`. Cuando un área tiene
código, suma una carpeta `diagramas/` con los diagramas de sus sistemas y procesos
(ADR-0030). Si su ADR es transversal, como el de `resources/`, la carpeta nace con su
primer diagrama y no tiene `adr/` ni `research/`.

`performance/` no es una carpeta de área: guarda documentos vivos, que cambian con cada
medición. Su ADR (el ADR-0020) vive en `adr/`, porque es transversal.

## Reglas de los ADRs

Un ADR (*Architecture Decision Record*) registra una decisión importante: el contexto,
las opciones evaluadas, lo que se eligió y por qué.

- **Numeración global y única:** `ADR-NNNN`, aunque el archivo viva en una carpeta de
  área. Nombre de archivo: `NNNN-titulo-corto.md`.
- **Plantilla:** [`adr/template.md`](adr/template.md).
- **Estados:** `Propuesto`, `Aceptado`, `Reemplazado`, `Descartado`.
- **Inmutables una vez aceptados.** Si se cambia una decisión, se escribe un ADR nuevo
  que reemplaza al anterior, y el viejo pasa a `Reemplazado por ADR-XXXX`.
  **Excepción, solo durante la etapa de investigación** (mientras no exista código): un
  ADR aceptado se puede corregir como fe de erratas, por un error o un malentendido
  (ADR-0014). Cada corrección se registra en el campo **Fe de erratas** del encabezado,
  con la fecha, el ticket y qué cambió. Cuando empieza el código, la inmutabilidad es
  estricta.
- **Un ADR por ticket** `tipo:investigación`, enlazados en ambas direcciones.
- **Cada ADR nuevo se agrega al índice** de abajo y, al aceptarse, tiene su caja en el
  [diagrama teórico](diagramas/teorico/README.md).

## Índice de ADRs

Para ver todas las decisiones de una vez, y cómo se conectan, está el
[diagrama teórico del proyecto](diagramas/teorico/README.md).

| ADR | Título | Área | Estado |
|---|---|---|---|
| [ADR-0001](adr/0001-registrar-decisiones-con-adrs.md) | Registrar decisiones con ADRs | Proceso | Aceptado |
| [ADR-0002](adr/0002-tickets-con-github-issues-projects.md) | Tickets con GitHub Issues + Projects | Proceso | Aceptado |
| [ADR-0003](adr/0003-lenguaje.md) | Lenguaje del engine y del juego | Transversal | Aceptado |
| [ADR-0004](adr/0004-capa-de-plataforma.md) | Capa de plataforma (ventana, input y tiempo) | Transversal | Aceptado |
| [ADR-0005](graphics/adr/0005-api-grafica.md) | API gráfica (Vulkan 1.3) | Gráficos | Aceptado |
| [ADR-0006](adr/0006-build-system-y-toolchain.md) | Build system y toolchain (CMake + Ninja, Clang/GCC) | Transversal | Aceptado |
| [ADR-0007](slicing/adr/0007-corte-de-mallas.md) | Corte de mallas (geométrico en la CPU, hasta donde llega la hoja, hendidura en cuña) | Corte de mallas | Aceptado |
| [ADR-0008](adr/0008-matematica.md) | Matemática propia (Y arriba, column-major, reverse-Z) | Transversal | Aceptado |
| [ADR-0009](adr/0009-subconjunto-de-cpp.md) | Subconjunto de C++ (sin excepciones ni RTTI, STL por zonas) | Transversal | Aceptado |
| [ADR-0010](adr/0010-estrategia-de-memoria.md) | Estrategia de memoria (regiones tocadas al iniciar, arenas por paso, TLSF para los pedazos) | Transversal | Aceptado |
| [ADR-0011](adr/0011-estrategia-de-testing.md) | Testing (GoogleTest, TDD en el núcleo, xfail por bug) | Transversal | Aceptado |
| [ADR-0012](adr/0012-arquitectura-del-engine.md) | Arquitectura del engine (ECS sparse set, capas, paso fijo) | Transversal | Aceptado |
| [ADR-0013](adr/0013-convenciones-y-analisis-estatico.md) | Convenciones de código y análisis estático | Transversal | Aceptado |
| [ADR-0014](adr/0014-metodologia-de-desarrollo.md) | Colaboración y metodología (modo dirigido, cortes verticales, DOD) | Proceso | Aceptado |
| [ADR-0015](animation/adr/0015-sistema-de-animacion.md) | Sistema de animación (por capas, LBS en la GPU, IK para el tajo) | Animación | Aceptado |
| [ADR-0016](physics/adr/0016-fisica.md) | Física propia (Soft Step, cápsulas por hueso, tajo barrido en su plano) | Física | Aceptado |
| [ADR-0017](adr/0017-pipeline-de-assets.md) | Pipeline de assets (Blender, glTF, binario cocinado en el build) | Transversal | Aceptado |
| [ADR-0018](gameplay/adr/0018-combate-y-desmembramiento.md) | Combate y desmembramiento (fuerza por área con umbral, espada clavada como secuencia, plano por el pecho) | Gameplay | Aceptado |
| [ADR-0019](adr/0019-licencias.md) | Licencias (código MIT, docs y assets CC BY 4.0) | Transversal | Aceptado |
| [ADR-0020](adr/0020-requisitos-y-presupuestos-de-rendimiento.md) | Requisitos y presupuestos de rendimiento (UHD 620, 60 fps, 640×360) | Transversal | Aceptado |
| [ADR-0021](adr/0021-herramientas-de-depuracion.md) | Herramientas de depuración (Dear ImGui, Tracy y `perf`, registro por frame propio, replay por paso) | Transversal | Aceptado |
| [ADR-0022](graphics/adr/0022-pipeline-de-render.md) | Pipeline de render (forward a 640×360, look PSX, blit *nearest* entero, tapa procedural) | Gráficos | Aceptado |
| [ADR-0023](ai/adr/0023-ia-y-navegacion.md) | IA de los zombies y navegación (BT plano, navmesh propia en el cocinador, ORCA, fichas de ataque) | IA | Aceptado |
| [ADR-0024](audio/adr/0024-audio.md) | Audio (mezclador propio en el callback de SDL3, cada sonido en el tiempo de su paso, capas del corte por material) | Audio | Aceptado |
| [ADR-0025](graphics/adr/0025-vfx-y-particulas.md) | VFX y partículas (en la CPU en el paso fijo, sangre con *screen-door*, *decals* de malla, capas de la tapa con un campo de distancia) | Gráficos | Aceptado |
| [ADR-0026](ui/adr/0026-ui-hud-y-menus.md) | UI, HUD y menús (*immediate mode* propio a 640×360, fuentes de píxeles OFL, 0 HUD por defecto con ayudas opcionales, subtítulos que no se apagan, color de acento para el daltonismo) | UI | Aceptado |
| [ADR-0027](levels/adr/0027-niveles-y-escenas.md) | Niveles y escenas (Blender como editor, un mundo continuo por zonas que entran a la simulación en un paso fijo, fases en texto, culling hasta la niebla) | Niveles | Aceptado |
| [ADR-0028](adr/0028-recursos-en-runtime-y-guardado.md) | Recursos en runtime y guardado (hilo de I/O propio, slots fijos por zona, paquete dentro del ejecutable en Release, recarga en caliente de lo visual, tarjeta de memoria de 8 KB) | Transversal | Aceptado |
| [ADR-0029](adr/0029-ci-cd.md) | CI/CD (contenedor de Arch con fecha fija, etapas con `ci-ok`; la CD la reemplaza el ADR-0035) | Transversal | Aceptado |
| [ADR-0030](adr/0030-diagramas-tecnicos.md) | Diagramas técnicos (D2, de lo macro a lo micro, verificados contra el código) | Transversal | Aceptado |
| [ADR-0031](camera/adr/0031-sistema-de-camara.md) | Sistema de cámara (tres estilos a elegir que el jugador no mueve, apuntado desde el pecho, cámara fuera de la simulación, cámara del tajo que acompaña la hoja) | Cámara | Aceptado |
| [ADR-0032](adr/0032-input-y-controles.md) | Input y controles (acciones con contextos, cada evento al paso de su *timestamp*, mouse crudo y stick por posición, esperar el frame de hace dos) | Transversal | Aceptado |
| [ADR-0033](adr/0033-organizacion-del-desarrollo-y-roadmap.md) | Organización del desarrollo y roadmap (un milestone por corte vertical, CD desde el esqueleto andante, tareas átomo sin épicas, roadmap vivo en `docs/plans/`) | Proceso | Aceptado |
| [ADR-0034](adr/0034-cinematicas.md) | Cinemáticas (en el engine, armadas en Blender, el mundo se detiene, corte seco de ida y la última toma termina interpolando hacia la cámara del jugador) | Gameplay | Aceptado |
| [ADR-0035](adr/0035-cd-y-distribucion.md) | CD y distribución (Linux en el SDK de *sniper* y Windows con llvm-mingw desde el primer tag, sin firma por ahora, builds reproducibles, borrador de GitHub como *staging* y luego itch.io) | Transversal | Aceptado |
| [ADR-0036](adr/0036-nombres-de-las-tablas-de-funciones-de-vulkan.md) | Nombres de las tablas de funciones de Vulkan (el nombre de la especificación, sin `m_`, solo en `engine/gpu`; reemplaza esa parte de la Decisión 2 del ADR-0013) | Transversal | Aceptado |
| [ADR-0037](adr/0037-decisiones-antes-del-codigo.md) | Los puntos de decisión se resuelven antes del código (Claude trae las opciones y escribe todo, el autor elige; reemplaza la marca `TODO(human)` de la Decisión 1.1 del ADR-0014) | Proceso | Aceptado |
| [ADR-0038](adr/0038-prueba-a-mano-antes-del-merge.md) | Lo que se juega o se ve se prueba a mano antes del merge ("Qué debo poder explicar" queda como guía de estudio; reemplaza esa parte de la Decisión 1.3 del ADR-0014) | Proceso | Aceptado |
| [ADR-0039](adr/0039-acciones-de-a-un-paso.md) | Las acciones de cada paso se arman justo antes de correrlo (reemplaza esa parte del orden del frame del ADR-0012, del camino de un evento del ADR-0032 y de la región de input del ADR-0010) | Transversal | Aceptado |
| [ADR-0040](adr/0040-ejecutable-y-bibliotecas-de-su-capa.md) | Un ejecutable puede enlazar bibliotecas de su propia capa (para probar la simulación del juego sin ventana ni GPU; reemplaza esa parte de la Decisión 2 del ADR-0012) | Transversal | Aceptado |
| [ADR-0041](adr/0041-entornos-de-prueba-y-herramientas-de-la-cd.md) | Dónde corren los tests de la CD y de dónde salen sus herramientas (*sniper* con UBSan y sin ASan, los de Vulkan en el contenedor de la CI, Wine con Xvfb, CMake de Kitware y GoogleTest con versión fija; reemplaza una parte de la Decisión 9 del ADR-0035, de la 5 del ADR-0011 y de la 7 del ADR-0006) | Transversal | Aceptado |
| [ADR-0042](adr/0042-shaders-en-el-paquete.md) | Los shaders compilados van en el paquete del ejecutable, y en desarrollo se leen sueltos (suma los `.spv` a lo que lleva el paquete en la Decisión 2 del ADR-0028) | Transversal | Aceptado |
