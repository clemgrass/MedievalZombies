# Diagramas del input

Los diagramas de `engine/input`, tal como está construido. Las reglas y la leyenda están en
[`docs/diagramas/`](../../diagramas/README.md), el nivel de arriba
([ADR-0030](../../adr/0030-diagramas-tecnicos.md)). Las decisiones que implementan son las del
[ADR-0032](../../adr/0032-input-y-controles.md) y el
[ADR-0039](../../adr/0039-acciones-de-a-un-paso.md).

## El reparto del input (proceso)

Guardar cada evento con su hora, darle a cada paso de la simulación lo que pasó antes de su
final y convertirlo en acciones. Así, el mismo gesto da lo mismo a cualquier FPS.

![El reparto del input, nivel de proceso](reparto.svg)

Fuente: [`reparto.d2`](reparto.d2). El ejemplo, [`reparto.ejemplo.d2`](reparto.ejemplo.d2), lo
escribe el test `InputDiagramTest.WritesTheDiagramExample` (`tests/input/diagram_test.cpp`) y lo
compara con el de esta carpeta (cómo funciona, en
[`docs/diagramas/`](../../diagramas/README.md#el-ejemplo-de-un-diagrama-de-proceso)).

**Lo que se lee en el diagrama:**

- **Una sola pregunta reparte todo:** qué pasó antes del final de este paso. Lo que llegó tarde,
  cuando su paso ya había corrido, cae en el primero del frame. Lo que pasó después del último
  espera.
- **En el ejemplo, un frame de 40 ms corre dos pasos.** La tecla baja en uno y sube en el otro,
  aunque los dos eventos se leyeron juntos. El movimiento del mouse, a los 38 ms, pasó después del
  segundo paso y lo recibe el tercero, en el frame siguiente.
- **Las acciones se arman de a un paso** (5), justo antes de correrlo. Si el paso 1 cambia el
  contexto, el 2 ya lo usa, aunque los dos corran en el mismo frame.
- **La simulación nunca ve una tecla.** En el ejemplo, la E y el movimiento del mouse le llegan
  como "apuntar" y como grados de guía.
- **La cola llena no pierde nada.** Lo que no cabe se suma en `m_overflow` y llega todo junto a un
  mismo paso. Lo que cambia es en qué paso cae, no cuánto suma.
