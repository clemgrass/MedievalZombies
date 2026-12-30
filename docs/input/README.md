# Input

Cómo llega lo que hace el jugador hasta el paso de la simulación que lo usa.

**Decisión:** el [ADR-0032](../adr/0032-input-y-controles.md), que es transversal y por eso vive
en `docs/adr/`. Su investigación está en
[`research/input-y-controles.md`](../research/input-y-controles.md).

**Código:** `engine/input`, sobre los eventos de `engine/platform` y el reloj de `engine/core`.
Hoy tiene tres piezas, que el juego todavía no usa:

- **El reparto** (`pending_input.h`): cada evento va al paso en que pasó, y no al frame en que se
  leyó. Cada paso recibe la suma de lo suyo (`step_input.h`).
- **El margen de una acción** (`press_buffer.h`): una presión que llega un poco antes de poder
  hacer la acción todavía vale unos pasos después.
- **Lo analógico** (`analog.h`): la zona muerta, la curva y la sensibilidad del stick, las cuentas
  del mouse en grados, y los gatillos como botones.

Falta la capa de acciones, que las une: los contextos, los controles por defecto y los disparadores
(#144).

- [`diagramas/`](diagramas/README.md): el diagrama del reparto, tal como está construido.
