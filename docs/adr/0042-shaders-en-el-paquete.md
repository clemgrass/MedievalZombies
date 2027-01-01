# ADR-0042: Los shaders compilados van en el paquete del ejecutable

- **Estado:** Aceptado
- **Fecha:** 2027-01-01
- **Ticket:** #134
- **Reemplaza / Reemplazado por:** suma los shaders compilados a la lista de lo que lleva el
  paquete de Release, en la Decisión 2 del ADR-0028. La misma lista está en el ADR-0006 (fe de
  erratas del #42) y en las Consecuencias del ADR-0017. El resto de los tres sigue igual

## Contexto y problema

El ADR-0028 decidió que en Release los recursos van en un paquete dentro del ejecutable, y que en
desarrollo son archivos sueltos. Su Decisión 2 dice qué lleva ese paquete: el mundo, el global, las
zonas, el binario de arranque y el de la música. No nombra los shaders compilados (`.spv`).

Hoy los `.spv` van en el ejecutable por otro camino: el build convierte cada uno en un `.cpp` con
sus números (`mz_embed_shaders`). Fue un atajo, porque el juego tenía que dibujar antes de que
existiera el cargador (#133). Este ticket (#134) construye el paquete, así que hay que decidir si
los shaders entran en él. Mover los que ya existen es otro ticket (#195), que necesita esta
respuesta.

Desde el primer PR con código, cambiar lo que dice un ADR aceptado pide uno nuevo (ADR-0033,
Decisión 9).

## Criterios

1. **Un solo camino** para todo lo que el juego lee, en desarrollo y en Release.
2. **Cambiar un shader no vuelve a enlazar el juego** mientras se desarrolla. La recarga en
   caliente (ADR-0028, Decisión 7) necesita lo mismo: un archivo que se pueda volver a leer.
3. **La release sigue siendo un solo archivo.**

## Opciones

| Opción | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **En el paquete** | Cada `.spv` es una entrada más, con su ruta como nombre. En desarrollo se lee suelto de la carpeta del build | El mismo camino que las mallas. Sirve para la recarga en caliente. Cambiar uno no enlaza nada | Si falta uno, se sabe al arrancar y no al compilar |
| **Como código, igual que hoy** | El build escribe un `.cpp` por shader | Nunca faltan, porque sin ellos no enlaza. No hay nada que leer ni validar | Cada cambio vuelve a enlazar el juego. La recarga en caliente necesita otro camino de todos modos |
| **Sueltos, al lado del ejecutable** | La release lleva una carpeta con los `.spv` | El más simple de leer | La release deja de ser un solo archivo, contra el ADR-0028 |

## Investigación

- **El tamaño no decide nada.** Medido en `release`: los dos shaders del juego pesan 2,3 KB
  (`mesh.vert`, 1652 bytes, y `mesh.frag`, 664), y el paquete con los dos modelos, 13,8 KB.
- **El paquete ya sirve para esto.** Una entrada es un nombre y unos bytes, y el formato no mira
  qué hay adentro. Lo que sí supone que todo es un asset es `loader::load()`, que valida lo que lee:
  los `.spv` necesitan una carga que entregue los bytes sin validarlos, y es de #195.
- **La alineación ya está resuelta.** Vulkan recibe el SPIR-V como palabras de 32 bits, y su tamaño
  tiene que ser múltiplo de 4. El cargador copia cada recurso a la arena alineado a 16 bytes, así que
  da lo mismo en qué byte del paquete empiece.
- **Unreal Engine** también los empaqueta: con *Share Material Shader Code*, el código de los
  shaders queda en archivos `ShaderArchive-*.ushaderbytecode`, que viajan en el `.pak` con el resto
  del contenido.
- **Esto no evita los tirones al crear un pipeline.** El SPIR-V es un formato intermedio que el
  driver todavía tiene que compilar. De eso se ocupa el `VkPipelineCache` (ADR-0028, Decisión 6).

## Decisión

**Los shaders compilados van en el paquete de Release, cada uno con la ruta de su `.spv` como
nombre.** En desarrollo se leen sueltos de la carpeta del build, como los demás recursos.

- #134 construye el paquete solo con los modelos.
- #195 suma los shaders y borra `mz_embed_shaders`.

Lo demás de la Decisión 2 del ADR-0028 no cambia: una sección propia del ejecutable, que
`platform::` encuentra y que se lee con `pread`.

## Consecuencias

**Se gana:**

- Un solo camino de carga. Lo que se prueba con una malla vale para un shader.
- En desarrollo, cambiar un shader compila ese shader y nada más.
- Las dos plataformas llevan el mismo SPIR-V, porque el paquete se arma una sola vez y la CD lo
  copia (ADR-0035).

**Se sacrifica:**

- **Un shader que falta se nota al arrancar,** no al enlazar. El juego tiene que decir cuál es, y es
  un criterio de #195.
- **El pipeline de la pantalla de carga** depende de una lectura. Se hace en la etapa cero, antes
  del primer frame, cuando esperar al disco está permitido (ADR-0028, Decisión 6).

**Queda abierto:** si los shaders van uno por entrada o juntos en el binario global, cuando ese
binario exista. Hoy son dos.

## Cómo lo defiendo

**¿Por qué no dejarlos como código, si así nunca faltan?**
Porque para recargarlos en caliente necesito leerlos de un archivo igual. Tendría dos caminos para
lo mismo, y el que se publica sería justo el que no uso mientras desarrollo.

**¿Y si alguien cambia un shader dentro del ejecutable?**
Puede, igual que puede cambiar el código. El paquete no es una medida de seguridad. La integridad
de la release la cubren su SHA-256 y su atestación (ADR-0035).

**¿No es más lento leerlos del disco?**
Son un par de lecturas de pocos KB antes del primer frame. Crear el pipeline, sin caché, tarda más
de 100 ms (ADR-0028).

## Referencias

- Khronos. *VkShaderModuleCreateInfo*.
  <https://docs.vulkan.org/refpages/latest/refpages/source/VkShaderModuleCreateInfo.html>
- Epic Games, foros. *Shaders from mounted pak are not loaded*, donde se ve el archivo de shaders
  dentro del `.pak`.
  <https://forums.unrealengine.com/t/shaders-from-mounted-pak-are-not-loaded-when-i-mount-the-pak-file-and-open-the-map-from-it/490142>
- Godot Engine. *Reducing stutter from shader (pipeline) compilations*, sobre el SPIR-V como formato
  intermedio.
  <https://docs.godotengine.org/en/4.5/tutorials/performance/pipeline_compilations.html>
