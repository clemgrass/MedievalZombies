# Diagramas de gráficos

Los diagramas de los sistemas y procesos de `engine/gpu` y del renderer, tal como están
construidos. Las reglas y la leyenda están en
[`docs/diagramas/`](../../diagramas/README.md), el nivel de arriba
([ADR-0030](../../adr/0030-diagramas-tecnicos.md)).

## El frame mínimo (proceso)

El render de cada vuelta del juego, después de los pasos de simulación
([el frame completo](../../diagramas/README.md#el-frame-completo-frame)): adquirir una imagen
del swapchain, dibujar las mallas a 640×360, agrandar el resultado a la ventana, enviarlo y
presentarlo, con 2 frames en vuelo.
Muestra también qué espera y qué señala cada paso: la fence de cada frame en vuelo, el semáforo
de imagen adquirida (uno por frame en vuelo) y el de render terminado (uno por imagen). Cómo se
reparte la memoria que se escribe en cada frame está en
[la subida a la GPU](#la-subida-a-la-gpu-proceso).

![El frame mínimo, nivel de proceso](frame-minimo.svg)

Fuente: [`frame-minimo.d2`](frame-minimo.d2). El ejemplo,
[`frame-minimo.ejemplo.d2`](frame-minimo.ejemplo.d2), lo escribe el test
`FrameDiagramTest.WritesTheDiagramExample` (`tests/renderer/frame_diagram_linux_test.cpp`) con lavapipe
y la ventana offscreen, y lo compara con el de esta carpeta (cómo funciona, en
[`docs/diagramas/`](../../diagramas/README.md#el-ejemplo-de-un-diagrama-de-proceso)).

**Lo que se lee en el diagrama:**

- **La fence y los semáforos.** La fence la espera la CPU (en `begin()`) y la señala la
  GPU: sincroniza la CPU con la GPU. Los semáforos los esperan y los señalan la GPU y la
  presentación: sincronizan trabajo de la GPU entre sí, sin que la CPU se entere.
- **Por qué el de render terminado va por imagen.** La presentación no tiene fence: lo
  único que dice que ya lo esperó es que su imagen vuelve a salir de
  `vkAcquireNextImageKHR`. El ejemplo muestra que el slot y la imagen no van juntos: los
  slots se turnan, pero el orden de las imágenes lo elige el driver.
- **El orden de `begin()`.** La fence se resetea recién cuando hay imagen: si la
  adquisición da `OUT_OF_DATE`, la fence sigue señalada, y la próxima vuelta no espera
  algo que nadie va a señalar.
- **Las dos salidas a `swapchain::recreate()`:** `begin()` vacío (`OUT_OF_DATE` al
  adquirir) y `present_result::recreate_swapchain` (`OUT_OF_DATE` o `SUBOPTIMAL` al
  presentar, o una imagen que llegó `SUBOPTIMAL`). El juego recrea también con el evento
  `resized`, porque en Wayland cambiar el tamaño no hace que la presentación avise.
- **Las mallas suben con el primer frame, y los pedazos de un corte, con el frame que los
  estrena:** en el mismo envío que los dibuja. No hace falta otro envío ni esperar a la GPU: la
  barrera de `uploader::record()` ordena la copia antes de la lectura. Va antes de
  `frame_target::begin()` porque dentro de una pasada no se puede copiar.
- **Qué objeto dibuja cada llamada** lo dice un número de 4 bytes en un push constant. Las matrices
  están todas juntas en el slot del frame. El descriptor set es uno solo: cambia el offset con que
  se liga, no lo que tiene escrito.
- **Un pedazo de una malla cortada son hasta dos llamadas, con el mismo número.** La primera dibuja
  los triángulos que el corte no tocó, sobre los vértices de la malla original, que no se copian.
  La segunda dibuja el borde y la tapa, sobre los vértices propios del pedazo. El ejemplo no tiene
  pedazos: su cubo está entero.
- **La profundidad se limpia a 0 y gana la mayor** (reverse-Z): por eso no importa en qué orden se
  dibujen los objetos.
- **Dibujar no espera a la pantalla.** El envío espera el semáforo de imagen adquirida recién
  en `CLEAR` y `BLIT`, las primeras etapas que tocan la imagen de la ventana. Los pasos 2 a 5
  no la usan, y pueden correr antes.
- **La primera barrera de `record_blit()` parte de esas mismas etapas.** Así queda encadenada a
  la espera, y el cambio de layout no ocurre mientras la pantalla todavía lee la imagen.
- **Hay un solo color y una sola profundidad,** no uno por frame en vuelo: los toca solo la GPU,
  que corre los frames en orden. Las barreras de `frame_target::begin()` esperan al frame
  anterior: a que el blit termine de leer el color, y a que termine de escribirse la profundidad.
- **Los bordes se pintan solo si existen.** En el ejemplo, 1280×720 no cubre 1366×768. Con un
  factor exacto (1920×1080) el blit escribe la ventana entera, y el clear sobraría.

## La subida a la GPU (proceso)

Cómo llegan los datos de una malla o de un pedazo a la memoria de la GPU: elegir la ruta y
reservar los bloques al iniciar, y en cada frame, repartir un bloque, escribir y, si hace
falta, copiar. Muestra también lo que vive un frame: el slot donde la CPU escribe, y los
pedazos soltados que esperan a que la GPU termine con ellos.

![Subida a la GPU, nivel de proceso](subida.svg)

Fuente: [`subida.d2`](subida.d2). El ejemplo, [`subida.ejemplo.d2`](subida.ejemplo.d2), lo
escribe el test `FrameMemoryTest.WritesTheDiagramExample` (`tests/gpu/frame_memory_test.cpp`)
con lavapipe, por las dos rutas y con frames de verdad.

**Lo que se lee en el diagrama:**

- **La ruta se decide una vez, al iniciar.** Después, cada `buffer_range` la lleva puesta: si
  está mapeado, la CPU escribe en él; si no, `upload()` escribe en el origen de las copias y
  anota la copia. Quien sube datos no pregunta cuál es.
- **Las asignaciones no dependen de cuántos recursos hay:** 3 en la ruta directa y 4 en la de
  staging. Todo lo demás es repartir esos bloques.
- **Los pedazos comparten un `VkBuffer`,** así que cortar no llama al driver. El segundo
  empieza en 128 y no en 100: un offset tiene que ser múltiplo del tamaño de un vértice (32).
- **La barrera de `record()`** hace que la GPU no lea los vértices antes de que la copia
  termine. En la ruta directa no hace falta: enviar comandos a la cola ya le muestra a la GPU
  lo que la CPU escribió antes.
- **Todo lo del frame parte de una sola espera,** la de la fence en `begin()`. Con ella, el
  frame 3 sabe que la GPU terminó el 1: su slot se puede volver a escribir, y lo que se soltó
  en el frame 1 se puede liberar.
- **Los slots se turnan,** igual que los frames en vuelo: mientras la GPU lee uno, la CPU
  escribe en el otro. Por eso el bloque mide el peor caso de un frame, por los frames en vuelo.
- **`end_frame()` va antes de enviar el frame.** Después, la GPU puede estar leyendo el slot, y
  en Debug, pedirle algo más al anillo aborta.
- **`retire()` no libera nada.** El lugar del pedazo sigue ocupado hasta el `collect()` de dos
  frames después. Si quedara libre antes, un pedazo nuevo se escribiría encima de uno que la GPU
  todavía dibuja.
- **`recycle()` recibe un tramo del slot de este frame,** así que no hay que esperar a que
  terminen las copias del anterior: salieron del otro slot. Al iniciar, en cambio, recibe el
  staging de `allocator`, y ahí sí hay que esperar a la GPU.
