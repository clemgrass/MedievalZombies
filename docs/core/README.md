# Base del engine

Lo que usan todos los sistemas del engine y que no es de ninguno.

**Decisiones:** son transversales y por eso viven en `docs/adr/`. Las del ECS son el
[ADR-0012](../adr/0012-arquitectura-del-engine.md) (ECS propio con *sparse sets*) y el
[ADR-0010](../adr/0010-estrategia-de-memoria.md) (capacidad fija, reservada al iniciar). Las del
game loop son de los mismos dos: paso fijo de 60 Hz con interpolación, y una arena por paso y
otra por frame. Las de las CVars y el hash del estado, el
[ADR-0021](../adr/0021-herramientas-de-depuracion.md) (Decisiones 7 y 8).

**Código:** `engine/core`. Hoy, esta área documenta cinco cosas:

- **El ECS:** las entidades, una tabla por tipo de componente, las consultas de varios
  componentes, todo recorrido en orden de id, y el mundo, que junta las tablas y destruye al
  terminar el paso las entidades marcadas.
- **El hash del estado** (`state_hash.h`): todo el estado de la simulación en un número de 64 bits,
  para comprobar que dos corridas con el mismo input dan lo mismo. Cada componente dice qué campos
  entran, o que es de presentación; el que no dice nada no compila. Lo usan los tests del juego
  (`tests/game`), que corren dos veces la misma traza de input, y después el *replay*.
- **Las colas de eventos** (`event_queue.h`): las órdenes que un sistema le deja a otro dentro de
  un mismo paso, en la arena del paso. El primer evento es el pedido de corte
  (`mz/slicing/slice_request.h`), que hoy emite la tecla del corte de prueba.
- **El game loop:** cuántos pasos tocan en cada frame (`fixed_timestep.h`), el orden de un frame
  (`game_loop.h`), y la posición de una entidad en el paso actual y en el anterior, que el render
  mezcla (`transform.h`).
- **Las CVars** (`cvar.h`): los valores que se ajustan jugando, sin recompilar. En los builds de
  desarrollo se cambian al arrancar, con `game --cvar game.orbit_radius=2`; con un nombre que no
  existe, el juego lista los que hay. En `release` cada una es una constante. Faltan el archivo
  con los valores cambiados y el panel.

Los diagramas, tal como están construidos:

- [`diagramas/`](diagramas/README.md): el ECS, el hash del estado y las colas de eventos.
- [`docs/diagramas/`](../diagramas/README.md#el-frame-completo-frame): el frame completo, con el
  game loop.
