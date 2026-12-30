# Base del engine

Lo que usan todos los sistemas del engine y que no es de ninguno.

**Decisiones:** son transversales y por eso viven en `docs/adr/`. Las del ECS son el
[ADR-0012](../adr/0012-arquitectura-del-engine.md) (ECS propio con *sparse sets*) y el
[ADR-0010](../adr/0010-estrategia-de-memoria.md) (capacidad fija, reservada al iniciar).

**Código:** `engine/core`. Hoy, esta área documenta el ECS: las entidades, una tabla por tipo
de componente, recorrida en orden de id, y el mundo, que las junta y destruye. Faltan la
destrucción diferida, las consultas de varios componentes, el hash del estado y las colas de
eventos.

- [`diagramas/`](diagramas/README.md): el diagrama del ECS, tal como está construido.
