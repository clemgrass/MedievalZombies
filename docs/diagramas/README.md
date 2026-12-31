# Diagramas técnicos

Diagramas que muestran cómo funciona el engine **tal como está construido**: qué
funciones recorre un dato, en qué orden, qué crea cada paso y con qué valores. Las
reglas vienen del [ADR-0030](../adr/0030-diagramas-tecnicos.md).

Un sistema nace con su diagrama en el primer PR que le da comportamiento.

## El frame completo (frame)

Una vuelta del loop: leer el reloj, correr los pasos de simulación que toquen, calcular el
alfa y dibujar entre los dos últimos pasos.

![El frame completo, nivel de frame](frame.svg)

Fuente: [`frame.d2`](frame.d2).

**Lo que se lee en el diagrama:**

- **El tiempo entra una vez y sale de a pasos.** `advance()` lo suma al acumulador y saca
  los pasos enteros. Lo que sobra no se pierde: espera al frame siguiente.
- **Con un frame de 25 ms** corre un paso (16,7 ms) y sobran 8,3 ms, que son medio paso:
  el alfa vale 0,5. Con otro igual hay 33,3 ms, justo dos pasos, y el alfa vuelve a 0.
- **`save_previous()` va primero en cada paso,** antes de que un sistema mueva algo. En un
  frame de 0 pasos no corre, y solo cambia el alfa: por eso el movimiento sigue siendo suave
  cuando la pantalla va más rápido que la simulación.
- **Las acciones se arman en cada paso, no todas al empezar el frame**
  ([ADR-0039](../adr/0039-acciones-de-a-un-paso.md)): si un paso cambia lo que significa un botón,
  el siguiente ya lo sabe, aunque los dos corran en el mismo frame.
- **Con el juego detenido no corre ningún paso,** y las mismas dos funciones (4) corren una vez por
  frame, antes de `run_frame()`. Hoy ese input se descarta: si se guardara, al volver caería todo
  junto en el primer paso.
- **Las entidades marcadas se destruyen antes de vaciar la arena del paso,** porque los
  eventos que viven ahí las pueden nombrar.
- **La simulación no sabe que existe la GPU.** Un corte deja los pedazos en el almacén de la CPU, y
  `sync()` pone la GPU al día una vez por frame, comparando. Por eso da lo mismo que en el frame
  hayan corrido 0 pasos u 8: un pedazo que nació y murió entre dos dibujos nunca se sube.
- **La imagen va hasta un paso atrás de la simulación.** Es lo que cuesta interpolar.
- **El tope de 8 pasos actúa antes que el de 250 ms:** 8 pasos son 133 ms.

## Los diagramas de cada área

El nivel de abajo:

- [`core/diagramas/`](../core/diagramas/README.md): el ECS de `engine/core` (crear una entidad,
  darle un componente, marcarla, destruirla al terminar el paso y recorrer una tabla o varias en
  orden de id), el hash del estado de la simulación y las colas de eventos entre los sistemas de
  un paso.
- [`graphics/diagramas/`](../graphics/diagramas/README.md): el frame mínimo
  (adquirir, dibujar a 640×360, agrandar a la ventana, enviar y presentar) y la subida a la GPU
  (elegir la ruta, reservar, repartir, escribir, copiar y, cuando la GPU terminó, liberar).
- [`slicing/diagramas/`](../slicing/diagramas/README.md): el corte de una malla estática en
  `engine/slicing` (clasificar, encontrar la sección, encadenar los contornos, partir, tapar y
  armar los pedazos), y en el juego, desde el pedido hasta las entidades de los pedazos.
- [`resources/diagramas/`](../resources/diagramas/README.md): la carga de un recurso en
  `engine/resources` (abrir el paquete, encontrar el recurso, leerlo y validarlo).
- [`input/diagramas/`](../input/diagramas/README.md): el input en `engine/input` (guardar los
  eventos con su hora, darle a cada paso lo que pasó antes de su final y convertirlo en acciones).

El piloto de la investigación quedó como historial en
[`research/diagramas-piloto/`](../research/diagramas-piloto/README.md).

**Dos excepciones** usan D2 pero no son diagramas técnicos:

- **El mapa del castillo**, en [`docs/vision/mapa/`](../vision/mapa/README.md): dibuja
  zonas del juego, no funciones ni datos. Por eso importa su propia leyenda. De los
  verificadores del ADR-0030, le toca (b), que cada SVG coincida con su `.d2`
  regenerado, pero no (c), que importe esta leyenda, ni los que leen el código.
- **El diagrama teórico del proyecto**, en [`teorico/`](teorico/README.md): muestra lo
  que eligió cada ADR aceptado y cómo se conectan las piezas, no el código. Es teórico e
  importa su propia leyenda. Como al mapa, de los verificadores le toca solo (b). Se
  actualiza en el PR que acepta un ADR.

## Dónde vive cada diagrama

| Nivel | Qué muestra | Dónde |
|---|---|---|
| **Frame** | El frame completo: pasos de simulación, render, presentación | aquí, en `docs/diagramas/` |
| **Sistema** | Un sistema dentro del paso: qué lee, qué escribe, qué colas usa | `docs/<área>/diagramas/` |
| **Proceso** | Un proceso de un sistema, función por función, con un ejemplo calculado por un test | `docs/<área>/diagramas/` |
| **Función** | Solo para una función que el código no alcanza a explicar | `docs/<área>/diagramas/` |

Cada carpeta `diagramas/` tiene un `README.md` que muestra sus SVG y enlaza al nivel de
arriba y a los de abajo.

## Leyenda

Vive en [`leyenda.d2`](leyenda.d2), y todos los diagramas la importan.

| Elemento | Forma | Clase | Color (repite lo que dice la forma) |
|---|---|---|---|
| Función | rectángulo redondeado, con su número de orden y `()` | `func` | azul |
| Dato en la CPU | paralelogramo | `data` | gris |
| Cola de eventos | cola (cilindro horizontal) | `queue` | naranjo |
| Recurso de la GPU | cilindro | `gpu` | verde |
| Sistema del ECS | contenedor que agrupa sus funciones | `system` | violeta |
| Módulo (target de CMake) | rectángulo con doble borde | `module` | turquesa |
| Ejemplo concreto | página | `example` | amarillo |
| Dato que entra o sale de una función | flecha punteada | `flow` | — |
| Ejemplo de un dato | línea sin flecha | `note` | — |

## Reglas de cada diagrama

- **Título** con el tipo y el alcance (por ejemplo, "Corte de una malla, nivel de
  proceso").
- **Líneas de una sola dirección**, con etiquetas específicas cuando la flecha no se
  explica sola. En un flujo función → dato → función, la flecha la explica el dato.
- **Todo elemento lleva su propio relleno**, para que se lea en tema claro y oscuro.
- **El id de cada dato es el nombre de su tipo** (`signed_distances`), y su etiqueta lo
  describe en español. Un tipo por dato.
- **Las funciones se nombran como en el código**, con `()`.
- **El `.d2` es la fuente y el SVG, su derivado.** Se revisa el `.d2`; el SVG se
  regenera con:

  ```sh
  d2 --layout elk --dark-theme 200 <diagrama>.d2 <diagrama>.svg
  ```

Los verificadores automáticos (nombres, SVG, leyenda, links, ejemplos y forma del flujo)
están en la Decisión del ADR-0030.

## El ejemplo de un diagrama de proceso

Los números de un diagrama de proceso los calcula un test (ADR-0030), que escribe el
fragmento `<diagrama>.ejemplo.d2`. El diagrama lo importa con
`...@"<diagrama>.ejemplo.d2"` (entre comillas: sin ellas, D2 corta el nombre en el punto).

- **El test escribe en el build, nunca en el repo:** en una carpeta `diagramas/` dentro
  de la de su suite. CMake se la da con una definición, `MZ_DIAGRAM_EXAMPLES_DIR`, y con
  otra, `MZ_DIAGRAMS_DIR`, la carpeta del repo donde vive el diagrama.
- **El mismo test compara su fragmento con el del repo,** que solo lee. Si no coinciden,
  falla y dice qué copiar. Las dos cosas las hace `expect_diagram_example()`
  (`mz/test/diagram_example.h`, en `tests/support`). Es el verificador (e) del ADR-0030, adelantado en cada test
  hasta que exista el verificador común.
- **Cuando el ejemplo cambia** (porque cambió el código, o el driver con el que corren
  los tests), se copia el fragmento del build a la carpeta del diagrama y se regenera el
  SVG.

El primero es el del [frame mínimo](../graphics/diagramas/README.md), que escribe
`FrameDiagramTest.WritesTheDiagramExample`.
