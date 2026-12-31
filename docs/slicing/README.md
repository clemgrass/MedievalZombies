# Corte de mallas

Decisiones e investigación de la feature estrella: cortar en tiempo real la malla de
un zombie con el tajo de la espada, incluidas las mallas animadas (skinned meshes), y
qué pasa con los pedazos.

**Estado:** [ADR-0007](adr/0007-corte-de-mallas.md) aceptado: corte geométrico en la CPU,
solo hasta donde llega la hoja (con una hendidura en cuña donde se detiene), tapas
cortando orejas, vértices nuevos des-deformados y pedazos agrupados por huesos.
Investigación:
[`research/prototipo-del-corte.md`](research/prototipo-del-corte.md).

**Código:** `engine/slicing`. Hoy clasifica los vértices, encuentra la sección, encadena
los contornos, parte los triángulos, tapa cada lado y arma los pedazos de una malla
estática. `cut_mesh()` corre todo eso en orden, `piece_store` guarda en la CPU los
pedazos que existen, y `piece_cache` le dice a otro sistema cuáles nacieron y cuáles
murieron desde la última vez que miró. En el juego, `game/simulation` cumple los pedidos
(`mz/game/cutting.h`): crea una entidad por pedazo. Se prueba con la tecla C, que corta el
poste de entrenamiento por un plano fijo y, si ya está cortado, lo repone.

Faltan la unión de los pedazos por huesos y los agujeros de la tapa (un contorno dentro de
otro), que por ahora quedan tapados. Por eso, si el corte pasa por encima del fondo de un
hueco, como el de un tazón, el piso del hueco sale como un pedazo aparte.

- [`diagramas/`](diagramas/README.md): el diagrama del corte, tal como está construido.
- [`adr/`](adr/): ADRs del área.
- [`research/`](research/): notas largas de investigación y resúmenes de papers.
