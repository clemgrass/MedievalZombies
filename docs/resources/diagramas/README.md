# Diagramas de los recursos

Los diagramas de `engine/resources`, tal como está construido. Las reglas y la leyenda están
en [`docs/diagramas/`](../../diagramas/README.md), el nivel de arriba
([ADR-0030](../../adr/0030-diagramas-tecnicos.md)). La decisión que implementan es la del
[ADR-0028](../../adr/0028-recursos-en-runtime-y-guardado.md).

## La carga de un recurso (proceso)

Encontrar el paquete y abrirlo una vez; después, por cada recurso, encontrarlo, leerlo a una arena
y validarlo. Un archivo suelto entra por el paso 2b, sin paquete.

![La carga de un recurso, nivel de proceso](carga.svg)

Fuente: [`carga.d2`](carga.d2). El ejemplo, [`carga.ejemplo.d2`](carga.ejemplo.d2), lo escribe
el test `ResourcesDiagramTest.WritesTheDiagramExample` (`tests/resources/loader_test.cpp`) y lo
compara con el de esta carpeta (cómo funciona, en
[`docs/diagramas/`](../../diagramas/README.md#el-ejemplo-de-un-diagrama-de-proceso)).

**Lo que se lee en el diagrama:**

- **El paquete es un tramo de otro archivo.** En Release, el `file` del paso 0 es el ejecutable, y
  recuerda dónde empieza la sección y cuánto mide. Desde ahí, todos los offsets se cuentan desde el
  inicio del paquete, y `read_file_at()` no deja leer más allá de su final, aunque el ejecutable
  siga. El ejemplo usa un paquete en un archivo aparte, que empieza en 0.
- **Se valida dos veces, y cada una mira otra cosa.** `read_package()` asegura que todo recurso
  cae dentro del paquete; `read_asset()`, que toda sección cae dentro del recurso. Con las dos,
  ningún offset lleva fuera de los bytes leídos.
- **El paquete nunca se lee entero.** Al abrirlo se leen a lo más 16 408 bytes, y cada recurso,
  cuando se pide. En el ejemplo, el paquete es tan chico que esa primera lectura ya lo trae
  completo; en uno de verdad es solo la tabla.
- **Los dos caminos se juntan en el paso 3.** Un archivo suelto es un tramo que empieza en 0 y
  mide lo que el archivo. Desde ahí, la lectura y la validación son las mismas.
- **Nada se convierte.** `asset_view` apunta a los bytes de la arena tal como salieron del disco.
- **La arena salta de 253 a 306.** El asset mide 50 bytes, y los 3 de más son el relleno para que
  empiece en un múltiplo de 16 (el 256), como pide `read_asset()`. En el paquete empezaba en el
  203: ahí la alineación no importa.
