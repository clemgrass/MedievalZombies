# Diagramas de la base del engine

Los diagramas de `engine/core`, tal como está construido. Las reglas y la leyenda están en
[`docs/diagramas/`](../../diagramas/README.md), el nivel de arriba
([ADR-0030](../../adr/0030-diagramas-tecnicos.md)). Las decisiones que implementan son las del
[ADR-0012](../../adr/0012-arquitectura-del-engine.md) y el
[ADR-0010](../../adr/0010-estrategia-de-memoria.md).

## El ECS (proceso)

Crear una entidad, darle un componente, marcarla para destruir, destruirla al terminar el paso, y
recorrer en orden de id una tabla o varias a la vez.

![El ECS, nivel de proceso](ecs.svg)

Fuente: [`ecs.d2`](ecs.d2). El ejemplo, [`ecs.ejemplo.d2`](ecs.ejemplo.d2), lo escribe el test
`EcsDiagramTest.WritesTheDiagramExample` (`tests/core/world_test.cpp`) y lo compara con el de
esta carpeta (cómo funciona, en
[`docs/diagramas/`](../../diagramas/README.md#el-ejemplo-de-un-diagrama-de-proceso)).

**Lo que se lee en el diagrama:**

- **Cada ejemplo tiene tres momentos:** antes, con la entidad 1 marcada, y después de terminar el
  paso.
- **Marcar no toca las tablas:** el denso y el disperso quedan iguales. Por eso se puede hacer en
  medio de un recorrido. Los recorridos, en cambio, ya saltan a la 1.
- **La consulta da las entidades que están en las dos tablas.** Es el AND de sus mapas de bits, y
  por eso sale en orden de id sin importar el orden de cada denso.
- **Al destruir la entidad 1, la 4 ocupa su lugar en el denso.** Era la última, y moverla deja
  el arreglo sin huecos sin correr a las demás. Solo cambia una posición del disperso: la de
  la 4, que pasa de 3 a 1.
- **El denso queda en el orden 0, 4, 3, y el recorrido sigue siendo 0, 3, 4.** El orden sale del
  mapa de bits, que solo dice quién tiene el componente. El del denso depende de qué se agregó
  y se quitó antes.
- **Un guion en el disperso es una entidad sin el componente.** En el código no hay una marca:
  queda un número viejo, que no vale porque el dueño que está en esa posición es otro.
- **La generación salta de 1 a 3.** Sube al crear y al destruir, así que es impar si la entidad
  vive. Un handle viejo a la entidad 1 tiene el índice correcto y la generación equivocada.

## El hash del estado (proceso)

Cómo el estado de la simulación se resume en un número de 64 bits: primero el registro de
entidades, después cada tabla, campo por campo.

![El hash del estado, nivel de proceso](hash-del-estado.svg)

Fuente: [`hash-del-estado.d2`](hash-del-estado.d2). El ejemplo,
[`hash-del-estado.ejemplo.d2`](hash-del-estado.ejemplo.d2), lo escribe el test
`StateHashDiagramTest.WritesTheDiagramExample` (`tests/core/state_hash_test.cpp`) y lo compara con
el de esta carpeta.

**Lo que se lee en el diagrama:**

- **Los índices libres también son estado.** La próxima entidad va a recibir el 1, el último que se
  liberó. Dos mundos con las mismas entidades vivas y otra lista de libres se separarían en la
  próxima alta.
- **Todo va en orden de id,** no en el del denso, que depende de la historia y no decide nada.
- **Un `float` entra por sus bits:** 1 es `0x3f800000`. Por eso basta un bit distinto para que
  cambie el hash.
- **Se mezclan los campos y no los bytes del componente:** entre dos campos puede haber relleno, y
  nadie le da un valor.
- **El brillo no entra** porque solo lo leería el render. Cada componente dice si es estado o
  presentación; el que no lo dice no compila.

## Las colas de eventos (proceso)

Cómo un sistema le deja una orden a otro dentro de un mismo paso: crear la cola, emitir, leer y
vaciar la arena.

![Las colas de eventos, nivel de proceso](colas-de-eventos.svg)

Fuente: [`colas-de-eventos.d2`](colas-de-eventos.d2). El ejemplo,
[`colas-de-eventos.ejemplo.d2`](colas-de-eventos.ejemplo.d2), lo escribe el test
`EventQueueDiagramTest.WritesTheDiagramExample` (`tests/core/event_queue_test.cpp`) y lo compara
con el de esta carpeta.

**Lo que se lee en el diagrama:**

- **Primero emiten todos y después leen todos.** `read()` cierra la cola, y un `emit()` posterior
  aborta en Debug: quien ya leyó no vería ese evento, y se borraría con el paso.
- **Leer no consume.** Los dos lectores reciben lo mismo, en el orden de emisión.
- **La memoria se pide una vez, para toda la capacidad.** Son 16 bytes para 4 golpes aunque se
  emitan 2.
- **Nadie vacía la cola.** Desaparece con la arena al terminar el paso, y el siguiente crea la
  suya.
