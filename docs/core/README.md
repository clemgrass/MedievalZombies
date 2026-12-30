# Base del engine

Lo que usan todos los sistemas del engine y que no es de ninguno.

**Decisiones:** son transversales y por eso viven en `docs/adr/`. Las del ECS son el
[ADR-0012](../adr/0012-arquitectura-del-engine.md) (ECS propio con *sparse sets*) y el
[ADR-0010](../adr/0010-estrategia-de-memoria.md) (capacidad fija, reservada al iniciar).

**Código:** `engine/core`. Hoy, esta área documenta el ECS: las entidades, una tabla por tipo
de componente, las consultas de varios componentes, todo recorrido en orden de id, y el mundo,
que junta las tablas y destruye al terminar el paso las entidades marcadas. Faltan el hash del
estado y las colas de eventos.

- [`diagramas/`](diagramas/README.md): el diagrama del ECS, tal como está construido.
