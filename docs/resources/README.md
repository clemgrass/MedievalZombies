# Recursos

Cómo llega un asset cocinado desde el disco hasta el juego.

**Decisión:** el [ADR-0028](../adr/0028-recursos-en-runtime-y-guardado.md), que es
transversal y por eso vive en `docs/adr/`. Su investigación está en
[`research/recursos-en-runtime-y-guardado.md`](../research/recursos-en-runtime-y-guardado.md).

**Código:** `engine/resources`, sobre los archivos de `engine/platform` y los formatos de
`engine/core` (el asset y el paquete). Hoy carga un recurso por su nombre, desde un archivo
suelto o desde un paquete, y lo valida. Cada carga espera al disco, así que solo sirve antes
del primer frame. Faltan el paquete dentro del ejecutable, el hilo de I/O, los slots de las
zonas y la subida a la GPU con presupuesto.

- [`diagramas/`](diagramas/README.md): el diagrama de la carga, tal como está construida.
