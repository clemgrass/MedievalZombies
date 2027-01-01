# Recursos

Cómo llega un asset cocinado desde el disco hasta el juego.

**Decisión:** el [ADR-0028](../adr/0028-recursos-en-runtime-y-guardado.md), que es
transversal y por eso vive en `docs/adr/`. Su investigación está en
[`research/recursos-en-runtime-y-guardado.md`](../research/recursos-en-runtime-y-guardado.md).

**Código:** `engine/resources`, sobre los archivos de `engine/platform` y los formatos de
`engine/core` (el asset y el paquete). Hoy carga un recurso por su nombre, desde un archivo
suelto o desde el paquete, y lo valida. Cada carga espera al disco, así que solo sirve antes
del primer frame. Faltan el hilo de I/O, los slots de las zonas y la subida a la GPU con
presupuesto.

**El paquete:** en `release`, el build junta los recursos cocinados en `assets/game.mzpak` y lo mete
en la sección `.mzpak` del ejecutable (`cmake/mz_package.cmake`). El juego es un solo archivo. Los
demás presets leen los archivos sueltos de la carpeta del build. Los shaders todavía van como código,
y pasan al paquete con #195 ([ADR-0042](../adr/0042-shaders-en-el-paquete.md)). Para ver la sección:

```sh
readelf --section-headers --wide build/release/game/game | grep mzpak
```

- [`diagramas/`](diagramas/README.md): el diagrama de la carga, tal como está construida.
