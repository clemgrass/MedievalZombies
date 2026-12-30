# ADR-0039: Las acciones de cada paso se arman justo antes de correrlo

- **Estado:** Aceptado
- **Fecha:** 2026-12-30
- **Ticket:** #144
- **Reemplaza / Reemplazado por:** reemplaza una parte del orden del frame del ADR-0012 (el
  punto 1: "input: eventos → acciones de cada paso"), del camino de un evento del ADR-0032 (el
  paso 1, donde se arman las acciones de todos los pasos del frame) y de la región de input del
  ADR-0010 (guarda los eventos, y ya no las acciones de hasta 8 pasos ni los controles). El
  resto de los tres sigue igual

## Contexto y problema

La simulación corre en pasos de 1/60 s, y un frame corre de 0 a 8 (ADR-0012). Cada paso recibe
las acciones del jugador, y cada evento va al paso en que pasó, según su *timestamp*
(ADR-0032). Los dos ADRs ponen ese trabajo **al empezar el frame**: se leen los eventos, se
arman las acciones de todos los pasos y después corren los pasos.

Pero qué acción da una tecla depende del **contexto** (el juego, la secuencia de la hoja
clavada, la cinemática, el menú), y el contexto lo puede cambiar **un paso**: la hoja se clava
en el paso 1, y desde ahí el mismo botón ya no ataca, sino que forcejea. Si las acciones de los
pasos 2 y 3 se armaron antes de correr el 1, usan el contexto viejo.

Cuántos pasos quedan mal depende de cuántos caben en un frame, es decir, de los FPS. Eso rompe
lo que el ADR-0032 promete: que el mismo gesto dé el mismo juego a cualquier FPS.

IN1.2 (#106) dejó la pieza que reparte los eventos lista para las dos formas, y la pregunta
abierta para la capa de acciones (#144). Desde el primer PR con código, cambiar lo que dice un
ADR aceptado pide un ADR nuevo (ADR-0033, Decisión 9).

## Criterios

1. **El mismo gesto da lo mismo a cualquier FPS** (ADR-0032).
2. **La simulación no lee la hora:** con la misma partida grabada, la hora sería otra
   (ADR-0021).
3. **Simple de explicar:** una regla, sin casos especiales.

## Opciones

| Opción | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **Todas al empezar el frame** | Lo que dicen los ADR-0012 y 0032 | El input queda entero en un lugar del frame, antes de la simulación | Un contexto que cambia en un paso llega tarde a los demás pasos del mismo frame |
| **Todas al empezar, y rehacerlas si el contexto cambia** | Se guardan los eventos y, cuando un paso cambia el contexto, se arman otra vez las acciones de los que faltan | El resultado es correcto | Dos caminos para lo mismo. Los disparadores (mantener, alternar) tienen estado, y habría que deshacerlo |
| **De a uno, justo antes de cada paso** | Los eventos se leen una vez por frame. Las acciones de un paso se arman al empezar ese paso, con el contexto que dejó el anterior | Una sola regla, y el resultado no depende de los FPS | El input se reparte entre el principio del frame y el de cada paso. El loop tiene que decir cuándo termina cada paso |

## Investigación

**La medición.** Una traza sintética de 60 s: un mouse con un evento cada 8 ms, y toques de 15 a
119 ms en tres teclas. Atacar abre una secuencia de 20 pasos en la que no se puede mover, guiar
ni esquivar. Se corrió con la capa de acciones de #144, y se contó cuántos de los 3600 pasos
reciben otras acciones que las correctas, que son las que usan siempre el contexto que dejó el
paso anterior:

| Forma | 20 FPS | 30 FPS | 60 FPS | 144 FPS |
|---|---|---|---|---|
| Todas al empezar el frame | 307 | 219 | 97 | 0 |
| De a uno | **0** | **0** | **0** | **0** |

A 20 FPS, el 8,5 % de los pasos recibe otra cosa. Cada diferencia puede ser un esquive que sale
o no sale. **A 60 FPS también falla:** el frame y el paso duran casi lo mismo, pero no
exactamente, y en la medición un tercio de los frames corrió 0 pasos y otro tercio, 2. A 144 FPS
ningún frame corre más de un paso, y las dos formas dan lo mismo.

El test `RawTraceProperty.EveryStepGetsTheSameAtAnyFrameRate` deja la prueba fija: la
misma traza cruda, con un contexto que cambia la propia simulación, corrida a seis FPS y con
frames irregulares.

**Cómo lo hacen otros.** El Input System de Unity, en el modo `ProcessEventsInFixedUpdate`,
procesa los eventos **en grupos, uno por paso fijo**, según en cuál cae su *timestamp*, y lo de
un paso incompleto espera. Es el mismo reparto. Su manual no dice si cada grupo se procesa justo
antes de su paso o todos antes del primero, que es lo que decide este ADR.

## Decisión

**Las acciones de cada paso se arman justo antes de correrlo, con el contexto que dejó el paso
anterior.** Los eventos se siguen leyendo una sola vez, al empezar el frame. El orden queda así:

```
1. platform: vaciar la cola de eventos (con su timestamp) → la cola del input
2. mientras el acumulador ≥ paso fijo:
     input: los eventos de este paso → contexto → controles → disparadores → sus acciones
     simulación: gameplay → combate → corte → física → animación
     VFX, y reiniciar la arena del paso
```

**El loop le dice a cada paso cuándo termina** (`step_end_ns`), porque de ahí sale qué eventos
le tocan. Esa hora es solo para la capa de input: **la simulación recibe las acciones, nunca la
hora.**

**Si el juego está detenido** (0 pasos: la pausa, la ventana minimizada), la capa arma las
acciones una vez por frame, con todo lo que llegó hasta ahí. Así el menú tiene su input, y lo
que se tocó durante la pausa no cae junto en el primer paso al volver.

## Consecuencias

**Se gana:**

- Un contexto que abre un paso vale desde el siguiente, corran los dos en el mismo frame o no.
- Nunca hay más de un paso armado: la región de input del ADR-0010 guarda solo los eventos, y
  las acciones del paso y la tabla de controles viven en la capa.
- El *replay* no cambia: sigue grabando las acciones de cada paso (ADR-0021), y se graban en el
  mismo lugar donde se arman.

**Se sacrifica:**

- El input ya no está en un solo lugar del frame: leer va al principio, y armar las acciones, en
  cada paso.
- `game_loop` pasa a los sistemas un dato más, y hay que cuidar que la hora no llegue a la
  simulación.

**No cambia:** la regla del *timestamp*, la espera del modo D antes de leer (ADR-0032), el tope
de 8 pasos ni el orden de los sistemas dentro del paso.

## Cómo lo defiendo

**¿Por qué no armas todo el input al empezar el frame, como la mayoría de los loops?**
Porque un paso puede cambiar qué significa un botón. Si la hoja se clava en el primer paso de
un frame de tres, los otros dos ya tendrían armadas las acciones de antes. A 144 FPS no
pasa, porque un frame corre un paso o ninguno. A 20 FPS, son dos pasos con el contexto viejo.

**¿Lo mediste, o es teoría?**
Lo medí con la misma traza a distintos FPS. Armando todo al empezar, el 8,5 % de los pasos
recibía otras acciones a 20 FPS, y casi el 3 % a 60. De a uno, ninguno.

**¿Y no es más caro?**
Es el mismo trabajo en otro momento: cada paso arma sus acciones una vez, igual que antes.

**Le pasas la hora a cada paso. ¿Eso no rompe el determinismo?**
La usa solo la capa de input, para saber qué eventos le tocan al paso. Lo que entra a la
simulación, y lo que graba el *replay*, son las acciones. Al reproducir una partida, esa hora
no hace falta.

## Referencias

- Fiedler, G. (2004). *Fix Your Timestep!* Gaffer On Games.
  <https://gafferongames.com/post/fix_your_timestep/>
- Unity Technologies. *Input System: Input in Fixed Update mode*.
  <https://docs.unity3d.com/Packages/com.unity.inputsystem@1.15/manual/timing-optimize-fixed-update.html>
