# ADR-0037: Los puntos de decisión se resuelven antes del código

- **Estado:** Aceptado
- **Fecha:** 2026-12-28
- **Ticket:** #180
- **Reemplaza / Reemplazado por:** reemplaza una parte del ADR-0014: en la Decisión 1.1,
  la marca `TODO(human)` del modo dirigido; y en Consecuencias, el uso del *Learning
  output style*, que existía para generar esa marca. La regla de no cerrar una tarea sin
  responder "Qué debo poder explicar", que aquí se repite del ADR-0014, la reemplaza el
  ADR-0038

## Contexto y problema

En este proyecto Claude escribe el código, y el autor da las ideas de cada sistema,
revisa todo y es responsable de entenderlo (ADR-0014). Cada sistema tiene **puntos de
decisión**: lugares donde hay varias soluciones válidas y elegir una cambia cómo se
comporta el juego o cuánto cuesta. Por ejemplo, qué GPU usar si hay varias, o qué hace el
frame con la ventana minimizada.

Para esos puntos, la Decisión 1.1 del ADR-0014 pide que Claude prepare el código
alrededor y deje un `TODO(human)`, y que el autor explique con sus palabras cómo
resolverlo. Eso pone la decisión **en medio de la implementación**: el código queda a
medias mientras se conversa, y el autor responde una pregunta abierta sin tener las
alternativas delante.

Hay que decidir cuándo y cómo llegan esos puntos al autor. Ya hay código en `main`, así
que el cambio pide un ADR (ADR-0033, Decisión 9).

**Fuera de alcance:** los `TODO(#N)` que apuntan al issue de una deuda técnica (ADR-0014,
Decisión 5). No son puntos de decisión, y siguen igual.

## Criterios

- **El autor decide el diseño:** ningún punto de decisión se resuelve sin que lo vea.
- **Comprensión:** el autor puede explicar cada elección y qué alternativas descartó.
- **Una revisión de la pieza completa:** el código llega terminado, con sus tests.
- **Poca ceremonia:** un solo momento de decisión por tarea, si se puede.
- **Honestidad:** el repo dice qué decidió el autor y qué escribió Claude.

## Opciones

| Opción | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **`TODO(human)` en el código** | Claude deja la marca y el autor explica la solución | La decisión se ve junto a su contexto en el código | El trabajo se detiene a la mitad. La pregunta es abierta: sin alternativas ni costos a la vista, es fácil pasar por alto una |
| **Opciones antes del código** | Claude junta los puntos de decisión en la propuesta de diseño, con alternativas, costos y una recomendación. El autor elige, y Claude escribe todo | Se comparan alternativas concretas. Cambiar de idea cuesta una frase, no código. El PR llega completo | Algún punto recién aparece al escribir, y hay que volver a preguntar |
| **Claude decide y lo explica en el PR** | Sin pregunta previa; el autor corrige al revisar | Es lo más rápido | El autor pasa de decidir a aprobar. Cambiar una elección obliga a rehacer código ya escrito |

## Investigación

- **La marca nunca llegó al código del repo.** Ningún commit de `engine/`, `game/`,
  `tools/`, `tests/` ni `cmake/` contiene un `TODO(human)`. Las decisiones de G1.1 (#103)
  y G1.2 (#104) se resolvieron en la conversación, entre opciones, y quedaron escritas en
  los PRs #173 y #174, en "Decisiones del autor".
- **Los *design docs* de Google** se escriben antes de empezar a programar y se
  concentran en las decisiones clave y sus *trade-offs*, con una sección de alternativas
  consideradas. Entre sus funciones está encontrar los problemas de diseño cuando
  cambiarlos todavía es barato (Ubl).
- **El *Learning output style* de Claude Code** está hecho para practicar escribiendo:
  Claude deja un `TODO(human)`, se detiene y espera a que la persona escriba esas líneas.
  Aquí el aprendizaje está en diseñar, revisar y entender (ADR-0014). El estilo
  *Explanatory* da las mismas explicaciones sin pedir código.

## Decisión

**No se usan marcas `TODO(human)`. Claude escribe todo el código, y los puntos de
decisión se resuelven antes de escribirlo.**

1. **La propuesta de diseño los junta.** Antes de programar una tarea, Claude presenta
   sus puntos de decisión con las alternativas, lo que cuesta cada una, dónde puede
   fallar y cuál recomienda. Yo elijo, ajusto o propongo otra.
2. **Si aparece uno nuevo al escribir,** Claude me lo presenta igual, con opciones. No lo
   decide en silencio ni deja una marca en el código.
3. **Los dos modos siguen, con sus labels.** Cambia quién parte: en `modo:dirigido`, yo
   explico primero el flujo y lo que quiero del sistema, y la propuesta de Claude sale de
   ahí; en `modo:propuesto`, Claude propone desde el principio.
4. **Lo decidido queda escrito** en el PR, en "Decisiones del autor", con el motivo.

Lo que me interesa es comparar las alternativas y entender por qué se elige una, y eso se
hace mejor conversando antes que completando un hueco en el código.

El resto del ADR-0014 sigue igual: reviso todo el código, nada entra a `main` sin esa
revisión, y una tarea no se cierra hasta que puedo responder su "Qué debo poder
explicar".

## Consecuencias

- **Se gana** un PR completo por tarea y un registro de qué se eligió y contra qué.
- **Se sacrifica** la práctica de resolver el punto sin ver antes las alternativas. Lo que
  asegura que entiendo la solución es la revisión y "Qué debo poder explicar".
- **`CLAUDE.md`** describe el modo dirigido de esta forma y deja de recomendar el
  *Learning output style*.
- **La auditoría** (`temas.md`) pasa a revisar que no haya ninguna marca `TODO(human)`, y
  que el PR diga qué decidió el autor.
- **La plantilla de PR** suma la sección "Decisiones del autor".
- **Los 11 issues abiertos** que tenían un `TODO(human)` lo dicen ahora como un punto a
  decidir en la propuesta de diseño. La pregunta de cada uno es la misma.
- La spec de la base y el plan de M0 no cambian: son el registro de su fecha.

## Cómo lo defiendo

**Si Claude escribe todo el código y además recomienda, ¿qué decides tú?**
El diseño. Claude me muestra las alternativas con sus costos, y yo elijo, ajusto o pido
otra. Cada elección queda en el PR con su motivo, y tengo que poder defenderla sin leer
la recomendación.

**¿Cómo evitas aprobar siempre lo que recomienda?**
La recomendación viene con las alternativas y con los casos en que puede fallar, así que
hay algo concreto que discutir. Además, la tarea no se cierra hasta que respondo las
preguntas de "Qué debo poder explicar".

**¿Por qué antes del código y no durante la revisión?**
Porque antes cambiar de idea cuesta una frase. En la revisión ya hay código y tests
escritos alrededor de esa elección, y es fácil dejarla solo porque ya está hecha.

## Referencias

- Malte Ubl, *Design Docs at Google*:
  <https://www.industrialempathy.com/posts/design-docs-at-google/>
- Claude Code, *Output styles* (*Learning* y *Explanatory*):
  <https://code.claude.com/docs/en/output-styles>
- PRs con decisiones resueltas entre opciones:
  <https://github.com/clemgrass/MedievalZombies/pull/173> y
  <https://github.com/clemgrass/MedievalZombies/pull/174>
