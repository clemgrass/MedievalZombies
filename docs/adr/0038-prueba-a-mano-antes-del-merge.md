# ADR-0038: Lo que se juega o se ve se prueba a mano antes del merge

- **Estado:** Aceptado
- **Fecha:** 2026-12-29
- **Ticket:** #198
- **Reemplaza / Reemplazado por:** reemplaza una parte de la Decisión 1.3 del ADR-0014:
  "Qué debo poder explicar" deja de ser obligatoria para cerrar una tarea. El ADR-0037
  repite esa regla en su Decisión y en "Cómo lo defiendo", y ahí también queda reemplazada

## Contexto y problema

Una tarea se cierra cuando cumple sus criterios, está en `main` y el autor respondió su
"Qué debo poder explicar" (ADR-0014, Decisión 1.3). Esas respuestas son la prueba de que
entendió lo que escribió Claude.

En la práctica, ese requisito frena el trabajo en el peor momento: la tarea ya está
terminada y probada, y la siguiente espera a un cuestionario. Entender un sistema toma más
que eso, y pasa sobre todo después, al verlo funcionar y al construir encima.

En cambio, hay algo que nadie más que el autor puede comprobar y que ninguna regla pide:
**cómo se juega y cómo se ve**. Los tests dicen que cada píxel cae donde debe, pero no que
el tajo pesa o que la cámara marea.

Hay que decidir qué tiene que hacer el autor antes de un merge y qué puede hacer a su
ritmo. Ya hay código en `main`, así que el cambio pide un ADR (ADR-0033, Decisión 9).

**Fuera de alcance:** los puntos de decisión antes del código (ADR-0037), la auditoría y
la revisión del PR (ADR-0014, Decisión 4), y los tests (ADR-0011). Siguen igual.

## Criterios

- **Avanzar:** nada espera a algo que se puede hacer después.
- **La experiencia de juego:** lo que solo una persona puede juzgar, lo juzga una persona.
- **Comprensión:** el autor sigue pudiendo explicar cada sistema.
- **Poca ceremonia:** una prueba corta y concreta, solo cuando hay algo que probar.

## Opciones

| Opción | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **Las preguntas cierran la tarea** (lo que había) | El autor responde "Qué debo poder explicar" antes de cerrar | Deja evidencia de comprensión en cada ticket | Frena tareas ya terminadas. Lo que se juega y se ve no tiene un control propio |
| **Prueba a mano obligatoria, preguntas como guía** | El autor prueba lo que se puede jugar o ver, y confirma. Las preguntas quedan en el ticket para estudiarlas | El control va donde ningún test llega. El estudio sigue el ritmo del autor | La comprensión ya no tiene una fecha: depende de la constancia del autor |
| **Las dos cosas obligatorias** | Prueba y respuestas antes del merge | El control más completo | Suma una espera a la que ya había |
| **Ninguna** | Bastan los tests, la auditoría y la CI | Lo más rápido | Un juego puede pasar todos sus tests y sentirse mal |

## Investigación

- **La guía de revisión de código de Google** no pide probar a mano cada cambio, pero
  dice que revisar el comportamiento importa más cuando el cambio afecta a quien usa el
  programa, como uno de interfaz: leyendo el código cuesta saber cómo se va a sentir. Si
  probarlo es incómodo, propone pedir una demostración.
- **El escalado de 640×360 (#133)** ya se probó así. Los tests comparaban los píxeles a
  1920×1080 y a 1366×768, y el autor lo miró en pantalla en los dos tamaños antes del PR.
  Bastó un comando y una línea por caso con lo que se tenía que ver.
- **El proyecto ya se apoya en probar jugando.** El roadmap define cada milestone por lo
  que se juega al cerrarlo, y el autor prueba el borrador de cada versión antes de
  publicarla (ADR-0035). Aquí esa prueba baja a cada PR.

## Decisión

**Todo lo que se pueda jugar o ver, lo pruebo a mano antes del merge. "Qué debo poder
explicar" queda como guía de estudio y no frena nada.**

1. **Qué se prueba:** cualquier cambio que se note al jugar. Lo visual (render,
   animación, efectos, interfaz) y el gameplay (controles, cámara, tajo, enemigos,
   física), y también el sonido.
2. **Claude prepara la prueba** en el PR, en "Prueba a mano": el comando, qué probar y
   qué debería notar en cada caso. Si no hay nada que jugar ni ver, lo dice.
3. **Yo la hago y la confirmo.** Sin mi confirmación no hay merge. Que los tests pasen, o
   una captura que revise Claude, no la reemplaza.
4. **"Qué debo poder explicar" sigue en cada tarea,** para estudiarla a mi ritmo. No
   bloquea el merge, el cierre ni la tarea siguiente.

Prefiero gastar mi atención donde ningún test llega, que es en cómo se siente el juego.
Entender cada sistema sigue siendo mi responsabilidad, pero lo hago mejor con el sistema
andando que respondiendo preguntas para poder cerrar un ticket.

## Consecuencias

- **Se gana** ritmo entre tareas, y un control de lo que se juega y se ve en cada PR, no
  solo al cerrar un milestone.
- **Se sacrifica** la evidencia de comprensión por ticket. Puedo atrasarme en estudiar, y
  nada me avisa. Quedan las decisiones que elijo antes del código, los ADRs con su "Cómo
  lo defiendo" y los diagramas.
- **La plantilla de PR** suma "Prueba a mano", y su lista de revisión ya no nombra "Qué
  debo poder explicar".
- **`docs/process/tickets.md`** cambia la definición de Hecho, y el formulario de tarea,
  la descripción de ese campo.
- **La auditoría** (`temas.md`) revisa que el PR traiga la prueba a mano, y deja de pedir
  las respuestas.
- **`CLAUDE.md`** describe la regla.
- **Las tareas ya cerradas** con preguntas sin responder no tienen nada pendiente.
- El ADR-0030 no cambia: las preguntas se estudian recorriendo el diagrama.

## Cómo lo defiendo

**Si ya no respondes las preguntas, ¿cómo sabemos que entiendes el código?**
Preguntándome. Las preguntas eran un medio, no la prueba. Elegí cada diseño entre
alternativas antes de que existiera el código, y los motivos están en los PRs y en los
ADRs. Lo que cambió es cuándo estudio cada sistema, no si tengo que poder explicarlo.

**¿Para qué probar a mano si tienes tests y una cobertura del 100 % en el núcleo?**
Porque responden cosas distintas. Un test dice que el tajo cortó donde debía; no dice que
se siente flácido. La cobertura dice que el código se ejecutó, no que el juego se ve bien.
Y el gameplay, que es lo que más se prueba jugando, no tiene esa meta (ADR-0011).

**¿Una prueba a mano no es poco confiable?**
Como prueba de que nada se rompió, sí, y por eso no reemplaza a ningún test. Sirve para
juzgar la experiencia, y cada PR dice qué probar y qué se debería notar, para que no
dependa de mi memoria. Si encuentro un error, entra con su test (ADR-0011).

## Referencias

- Google, *What to look for in a code review*, sección *Functionality*:
  <https://google.github.io/eng-practices/review/reviewer/looking-for.html>
- La prueba a mano del escalado, en el PR del #133:
  <https://github.com/clemgrass/MedievalZombies/pull/196>
