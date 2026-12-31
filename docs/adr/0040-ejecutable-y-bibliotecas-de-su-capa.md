# ADR-0040: Un ejecutable puede enlazar bibliotecas de su propia capa

- **Estado:** Aceptado
- **Fecha:** 2026-12-31
- **Ticket:** #152
- **Reemplaza / Reemplazado por:** reemplaza una parte de la Decisión 2 del ADR-0012 ("cada
  módulo es un target y solo enlaza con los de abajo"), solo para los ejecutables. Las capas y
  su orden siguen igual

## Contexto y problema

El ADR-0012 ordena los módulos en capas (`platform` → `core` → `gpu` → sistemas → `game`), y
CMake falla si uno enlaza con otro de su capa o de una superior.

El corte mínimo en el juego (#152) trae el primer código de `game/` que hay que probar sin
ventana ni GPU: lo que pasa en cada paso de simulación. Su criterio es que dos corridas con la
misma traza de input den el mismo hash del estado, y eso lo comprueba un test. Pero un test no
puede enlazar un ejecutable. Ese código tiene que vivir en una biblioteca, `game_simulation`, que
enlacen el juego y `tests/game`.

La biblioteca es de la capa `game`, porque son reglas de este juego y no del engine. El
ejecutable también. Con la Decisión 2 tal cual, `game` no la puede enlazar. Desde el primer PR con
código, cambiar una decisión aceptada pide un ADR nuevo (ADR-0033, Decisión 9).

## Criterios

1. **La simulación se prueba sin ventana ni GPU,** con el mismo código que corre el juego.
2. **El grafo de módulos sigue sin ciclos,** y lo revisa la herramienta, no la memoria de quien
   escribe.
3. **La excepción más chica que alcance.**

## Opciones

| Opción | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **Un ejecutable puede enlazar bibliotecas de su capa** | El chequeo deja pasar ese caso y ninguno más | La simulación se compila una vez, y los tests enlazan lo mismo que el juego. Los ciclos siguen sin poder formarse | Una excepción a la regla. Se puede usar para juntar en `game` cosas que deberían ser del engine |
| **Compilar los archivos dos veces** | Sin biblioteca: `tests/game` compila los mismos `.cpp` | No toca la regla | Los mismos archivos se compilan dos veces, y su lista se comparte entre dos carpetas. Nada dice que la simulación es una pieza aparte |
| **Una capa nueva, `simulation`** | Entre los sistemas y `game` | La regla queda sin excepciones | Una capa para un solo módulo, que ningún otro usa. También cambia el ADR-0012, y más: la lista de capas |

## Investigación

- **El patrón tiene nombre.** Meszaros lo llama *Humble Executable*, una variante del *Humble
  Object*: se saca toda la lógica del ejecutable a un componente que los tests llaman directo, y
  lo que queda en el ejecutable es una capa fina.
- **Godot hace lo contrario:** compila los tests dentro del ejecutable del engine, con
  `scons tests=yes`, y los corre con `--test`. Así no necesita separar nada, pero probar algo pide
  el engine entero.
- **Por qué no puede haber ciclos.** Para un ciclo, algo tendría que enlazar al ejecutable. Lo
  comprobé: CMake se niega a configurar (`Target "a" of type EXECUTABLE may not be linked into
  another target`), salvo que el ejecutable tenga la propiedad `ENABLE_EXPORTS`, que es para
  programas con *plugins*. Ningún target del proyecto la usa.
- **La capa `tool` ya funciona así:** `mz_cook` es un ejecutable que solo llama a la biblioteca
  `tools_cooker`, y las dos son de la misma capa. No sirve como permiso, porque las herramientas
  están fuera de la pila, pero muestra que la forma alcanza.

## Decisión

**Un ejecutable puede enlazar bibliotecas de su propia capa.** Lo demás de la Decisión 2 del
ADR-0012 sigue igual:

- una **biblioteca** solo enlaza con capas de más abajo;
- un **ejecutable** no enlaza con una capa de más arriba.

La regla la sigue haciendo cumplir `cmake/mz_module.cmake`, y vale para cualquier capa.

## Consecuencias

**Se gana:**

- `game_simulation` no puede usar la GPU sin que se note: `engine_gpu` no está en su
  `CMakeLists.txt`, y un `#include` de sus headers no compila.
- `tests/game` corre la simulación completa, desde los eventos del teclado hasta el hash, sin
  abrir una ventana.

**Se sacrifica:**

- La regla ya no se dice en una frase. Dos casos de `tests/cmake` la fijan: un ejecutable con una
  biblioteca de su capa configura, y uno con una capa de más arriba falla.
- **Que no use la ventana lo cuida la revisión.** `engine_platform` le llega a través de
  `engine_input`, cuyos headers usan sus tipos, así que un `#include` de la ventana sí compila.
- **El chequeo no distingue qué es del juego y qué es del engine.** Una biblioteca de la capa
  `game` puede terminar juntando sistemas que deberían vivir en `engine/`. Eso se ve en la
  revisión: si algo no nombra nada de este juego, va en el engine.

**No cambia:** dos bibliotecas de la misma capa siguen sin poder enlazarse. Si el juego necesita
otra biblioteca que use `game_simulation`, es una decisión nueva.

## Cómo lo defiendo

**¿No es romper tu propia arquitectura en capas?**
Las capas están para que no haya ciclos y para que lo de abajo no conozca lo de arriba. Un
ejecutable es el final del grafo: nada lo enlaza. Dejar que use una biblioteca de su capa no
rompe ninguna de las dos cosas.

**¿Por qué no compilar los `.cpp` también en los tests?**
Funciona, pero la separación quedaría solo en una lista de archivos. Con una biblioteca, la
simulación declara de qué depende.

**¿Y por qué no una capa nueva?**
Tendría un solo módulo. Una capa sirve para ordenar varios.

## Referencias

- Meszaros, G. (2007). *xUnit Test Patterns*. Addison-Wesley. "Humble Object", variante "Humble
  Executable": <http://xunitpatterns.com/Humble%20Object.html>
- Godot Engine. *Unit testing*.
  <https://docs.godotengine.org/en/stable/engine_details/architecture/unit_testing.html>
- CMake. *ENABLE_EXPORTS*.
  <https://cmake.org/cmake/help/latest/prop_tgt/ENABLE_EXPORTS.html>
