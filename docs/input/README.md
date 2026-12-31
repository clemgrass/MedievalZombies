# Input

Cómo llega lo que hace el jugador hasta el paso de la simulación que lo usa.

**Decisiones:** el [ADR-0032](../adr/0032-input-y-controles.md) y el
[ADR-0039](../adr/0039-acciones-de-a-un-paso.md) (las acciones de cada paso se arman justo antes
de correrlo), que son transversales y por eso viven en `docs/adr/`. La investigación del primero
está en [`research/input-y-controles.md`](../research/input-y-controles.md).

**Código:** `engine/input`, sobre los eventos de `engine/platform` y el reloj de `engine/core`.
Tiene cuatro piezas:

- **El reparto** (`pending_input.h`): cada evento va al paso en que pasó, y no al frame en que se
  leyó. Cada paso recibe la suma de lo suyo (`step_input.h`).
- **El margen de una acción** (`press_buffer.h`): una presión que llega un poco antes de poder
  hacer la acción todavía vale unos pasos después.
- **Lo analógico** (`analog.h`): la zona muerta, la curva y la sensibilidad del stick, las cuentas
  del mouse en grados, y los gatillos como botones.

- **La capa de acciones** (`action_map.h`): convierte lo que recibió un paso en acciones, que es lo
  único que ve el gameplay. El contexto (el juego, una secuencia, la cinemática o el menú) dice
  cuáles se escuchan; los controles (`controls.h`), qué teclas y botones las dan; y los
  disparadores (`triggers.h`), si basta con apretar, hay que mantener, se alterna o se repite.

El juego arma las acciones de cada paso y se las da a la simulación. Hoy usa una sola, el corte de
prueba (la tecla C). Para verlas todas, `MZ_INPUT_TRACE=1` las escribe en la terminal.

**Falta:** el mando (#211); guiar la espada y, con eso, capturar el mouse (IN5 del
[roadmap](../plans/roadmap.md)); y usar el margen de una acción, que llega con esquivar.

- [`diagramas/`](diagramas/README.md): el diagrama del reparto, tal como está construido.
