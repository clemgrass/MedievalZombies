# Diagramas del corte

Los diagramas de `engine/slicing`, tal como está construido. Las reglas y la leyenda están en
[`docs/diagramas/`](../../diagramas/README.md), el nivel de arriba
([ADR-0030](../../adr/0030-diagramas-tecnicos.md)). La decisión que implementan es la del
[ADR-0007](../adr/0007-corte-de-mallas.md).

## El corte de una malla estática (proceso)

Los pasos que parten una malla con un plano: clasificar los vértices, encontrar la sección,
encadenar los contornos, partir los triángulos, tapar cada lado y armar los pedazos. Los corre
`cut_mesh()` (`mz/slicing/cut.h`), en ese orden. Antes y después está lo que pone el juego con
`mz::game::slice()` (`mz/game/cutting.h`): el pedido, la copia de los pedazos en el almacén y sus
entidades.

![El corte de una malla estática, nivel de proceso](corte.svg)

Fuente: [`corte.d2`](corte.d2). El ejemplo lo escriben dos tests, cada uno su parte, y la comparan
con la de esta carpeta (cómo funciona, en
[`docs/diagramas/`](../../diagramas/README.md#el-ejemplo-de-un-diagrama-de-proceso)):

- [`corte.ejemplo.d2`](corte.ejemplo.d2), los pasos 1 a 6:
  `SlicingDiagramTest.WritesTheDiagramExample` (`tests/slicing/diagram_test.cpp`);
- [`corte.juego.ejemplo.d2`](corte.juego.ejemplo.d2), el pedido y los pasos 7 y 8:
  `GameDiagramTest.WritesTheDiagramExample` (`tests/game/diagram_test.cpp`).

**Lo que se lee en el diagrama:**

- **Se mueve el plano, no la malla.** El tajo llega en coordenadas del mundo, y el paso 0 lo lleva al
  espacio de la malla. Es una sola cuenta, en vez de una por vértice.
- **El resultado cambia de dueño en el paso 7.** `mesh_pieces` vive en la arena del paso y muere con
  él. Lo que va a durar se copia al almacén, y la entidad guarda solo su handle.
- **La simulación no toca la GPU.** Termina en `severed_piece`. El render compara el almacén con lo
  que ya tiene, una vez por frame, y sube lo que falta (`game/src/gpu_pieces.h`).
- **El blanco no desaparece en medio del paso:** queda marcado y se destruye al final. Si otro pedido
  del mismo paso lo nombra, se salta.

- **Las distancias se miden una sola vez.** Los pasos 2, 4 y 6 leen `signed_distances`, y
  ninguno vuelve a preguntarle al plano. Por eso dos triángulos vecinos nunca se contradicen sobre un
  vértice que comparten.
- **Los contornos se conocen antes de partir nada.** Los pasos 2 y 3 no tocan la malla. Si la
  línea queda abierta, el corte se detiene ahí, con un error y sin nada a medio partir.
- **El contorno se arma siguiendo números.** Los segmentos nombran sus puntos por número, y
  `chain_contours()` no recibe las distancias ni mira una posición. En el ejemplo, la vuelta
  pasa por los 8 puntos y vuelve al 0.
- **La tapa no necesita los triángulos partidos.** El paso 5 lee los puntos y los contornos, no
  `split_mesh`. La piel y la tapa se juntan porque las dos copian la posición del mismo punto de
  corte, bit a bit.
- **Se triangula una vez y salen dos tapas.** En el ejemplo, la primera oreja une los puntos 0, 1
  y 7. El lado negativo la recibe como (0, 1, 7), con los índices corridos en 8, y mira hacia
  arriba. El positivo la recibe girada, (0, 7, 1), y mira hacia abajo.
- **8 puntos dan 6 triángulos.** Un contorno de n puntos da siempre n − 2 por lado. Los 4 puntos
  de la mitad de los lados del cuadrado no se quitan: la piel los usa.
- **Los pedazos salen de las aristas, no del lado.** El paso 6 une los dos vértices de cada
  arista que el plano no cruza, y cada grupo que queda unido es un pedazo. Por eso una "U"
  cortada a través de las dos patas da 3: las patas están del mismo lado, pero nada las une.
- **Un pedazo se dibuja en dos partes.** En el ejemplo, cada mitad del cubo tiene 2 triángulos que
  el plano no tocó, que son solo índices sobre los 24 vértices del modelo, y 18 sobre 28 vértices
  propios: 8 copias de los originales del borde, 12 nuevos y 8 de la tapa.
- **El origen dice qué vértices son el mismo lugar.** Los del modelo van del 0 al 23, y desde el 24
  siguen los puntos de corte: el origen 24 es el punto 0. La piel y la tapa tienen vértices
  distintos con el mismo origen, y así se comprueba que el pedazo está cerrado.
- **Un punto de corte no es un vértice nuevo.** El punto es uno por arista *soldada*. El vértice
  es uno por arista *de la malla*: en una costura hay dos, en la misma posición y con otra
  normal u otra UV. En el ejemplo, los 8 puntos del cubo son 12 vértices nuevos: las 4 aristas
  verticales son costuras, y las 4 diagonales no.
- **Los segmentos ya vienen orientados.** El triángulo 0 aporta el segmento 0 → 1, y el vecino
  que comparte la arista del punto 1 aporta uno que empieza en 1.
- **Los índices nuevos siguen a los del modelo.** Con 24 vértices, el 24 es el primero nuevo. En
  `split_mesh` solo está lo que cambió: un triángulo entero queda del lado de cualquiera de sus
  vértices.
