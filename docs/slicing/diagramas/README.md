# Diagramas del corte

Los diagramas de `engine/slicing`, tal como está construido. Las reglas y la leyenda están en
[`docs/diagramas/`](../../diagramas/README.md), el nivel de arriba
([ADR-0030](../../adr/0030-diagramas-tecnicos.md)). La decisión que implementan es la del
[ADR-0007](../adr/0007-corte-de-mallas.md).

## El corte de una malla estática (proceso)

Los pasos que parten una malla con un plano: clasificar los vértices, encontrar la sección y
partir los triángulos. Faltan los contornos, la tapa y los pedazos, que se suman a este mismo
diagrama cuando existan.

![El corte de una malla estática, nivel de proceso](corte.svg)

Fuente: [`corte.d2`](corte.d2). El ejemplo, [`corte.ejemplo.d2`](corte.ejemplo.d2), lo escribe
el test `SlicingDiagramTest.WritesTheDiagramExample` (`tests/slicing/diagram_test.cpp`) y lo
compara con el de esta carpeta (cómo funciona, en
[`docs/diagramas/`](../../diagramas/README.md#el-ejemplo-de-un-diagrama-de-proceso)).

**Lo que se lee en el diagrama:**

- **Las distancias se miden una sola vez.** Los pasos 2 y 3 leen `signed_distances`, y ninguno
  vuelve a preguntarle al plano. Por eso dos triángulos vecinos nunca se contradicen sobre un
  vértice que comparten.
- **La sección no parte nada.** `find_section()` solo recorre los triángulos cruzados. Los
  contornos se pueden armar entre el paso 2 y el 3, antes de tocar la malla.
- **Un punto de corte no es un vértice nuevo.** El punto es uno por arista *soldada*. El vértice
  es uno por arista *de la malla*: en una costura hay dos, en la misma posición y con otra
  normal u otra UV. En el ejemplo, los 8 puntos del cubo son 12 vértices nuevos: las 4 aristas
  verticales son costuras, y las 4 diagonales no.
- **Los segmentos ya vienen orientados.** El triángulo 0 aporta el segmento 0 → 1, y el vecino
  que comparte la arista del punto 1 aporta uno que empieza en 1.
- **Los índices nuevos siguen a los del modelo.** Con 24 vértices, el 24 es el primero nuevo. En
  `split_mesh` solo está lo que cambió: un triángulo entero queda del lado de cualquiera de sus
  vértices.
