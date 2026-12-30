# Base del engine

Lo que usan todos los sistemas del engine y que no es de ninguno.

**Decisiones:** son transversales y por eso viven en `docs/adr/`. Las del ECS son el
[ADR-0012](../adr/0012-arquitectura-del-engine.md) (ECS propio con *sparse sets*) y el
[ADR-0010](../adr/0010-estrategia-de-memoria.md) (capacidad fija, reservada al iniciar). Las del
game loop son de los mismos dos: paso fijo de 60 Hz con interpolación, y una arena por paso y
otra por frame.

**Código:** `engine/core`. Hoy, esta área documenta tres cosas:

- **El ECS:** las entidades, una tabla por tipo de componente, las consultas de varios
  componentes, todo recorrido en orden de id, y el mundo, que junta las tablas y destruye al
  terminar el paso las entidades marcadas. Falta el hash del estado.
- **Las colas de eventos** (`event_queue.h`): las órdenes que un sistema le deja a otro dentro de
  un mismo paso, en la arena del paso. El primer evento es el pedido de corte
  (`mz/slicing/slice_request.h`), que el juego va a usar desde #152.
- **El game loop:** cuántos pasos tocan en cada frame (`fixed_timestep.h`), el orden de un frame
  (`game_loop.h`), y la posición de una entidad en el paso actual y en el anterior, que el render
  mezcla (`transform.h`).

Los diagramas, tal como están construidos:

- [`diagramas/`](diagramas/README.md): el ECS y las colas de eventos.
- [`docs/diagramas/`](../diagramas/README.md#el-frame-completo-frame): el frame completo, con el
  game loop.
