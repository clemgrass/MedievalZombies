# Créditos y licencias de terceros

Las licencias del proyecto están en el [ADR-0019](docs/adr/0019-licencias.md):

- **Código:** MIT ([`LICENSE`](LICENSE)).
- **Documentación y assets propios:** CC BY 4.0
  ([`LICENSES/CC-BY-4.0.txt`](LICENSES/CC-BY-4.0.txt)).
- La asignación de licencias por carpeta está en [`REUSE.toml`](REUSE.toml).

## Assets de terceros

Solo se aceptan assets con licencia **CC0** o **CC BY**. Cada asset de CC BY necesita su
fila en esta tabla, porque la licencia exige dar crédito. Los CC0 se registran igual,
para saber de dónde vino cada archivo.

| Asset | Autor | Fuente (URL) | Licencia | Archivos en el repo |
|---|---|---|---|---|
| *Todavía no hay assets de terceros.* | | | | |

## Dependencias

| Dependencia | Licencia | Uso |
|---|---|---|
| [SDL3](https://github.com/libsdl-org/SDL) | zlib | Ventana, input, tiempo y audio (ADR-0004) |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | Apache-2.0 o MIT | API gráfica (ADR-0005) |
| [cgltf](https://github.com/jkuhlmann/cgltf) | MIT | Leer glTF, solo en el cocinador de assets; la versión 1.15, copiada en `tools/third_party/cgltf/` con su `LICENSE` (ADR-0017) |
| [stb_image](https://github.com/nothings/stb) | MIT (o dominio público; se usa bajo MIT) | Decodificar PNG, solo en el cocinador de assets (ADR-0017) |
| [stb_vorbis](https://github.com/nothings/stb) | MIT (o dominio público; se usa bajo MIT) | Decodificar la música (Vorbis) en el juego (ADR-0024) |
| [dr_flac](https://github.com/mackron/dr_libs) | MIT-0 (o dominio público; se usa bajo MIT-0) | Leer los sonidos fuente (FLAC), solo en el cocinador de assets (ADR-0024) |
| [libvorbis](https://xiph.org/vorbis/) | BSD-3-Clause | Codificar la música en Vorbis, solo en el cocinador de assets (ADR-0024) |
| [libogg](https://xiph.org/ogg/) | BSD-3-Clause | Contenedor Ogg de la música, solo en el cocinador de assets (ADR-0024) |
| [Tracy](https://github.com/wolfpld/tracy) | BSD-3-Clause | Profiler: el cliente se compila dentro del juego solo en `relwithdebinfo`; no se distribuye (ADR-0021) |
| [GoogleTest](https://github.com/google/googletest) | BSD-3-Clause | Tests del engine, solo en los ejecutables de tests; en la CD se baja con la versión fijada; no se distribuye (ADR-0011, ADR-0041) |
| [lavapipe](https://docs.mesa3d.org/drivers/llvmpipe.html) (Mesa) | MIT | Driver de Vulkan por software: los tests de la ventana corren sin GPU y sin pantalla; no se distribuye (ADR-0011) |
| [Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader) | Apache-2.0 | Carga el driver de Vulkan en los tests; no se distribuye: el juego usa el loader del sistema del jugador, que SDL3 carga en runtime (ADR-0035) |
| [Blender](https://www.blender.org) | GPL-3.0-or-later | Herramienta: exporta los `.blend` a glTF en el build, con la versión fijada; se baja aparte (tarball oficial con su `sha256`) y no se distribuye (ADR-0017) |
| [CMake](https://cmake.org) | BSD-3-Clause | Herramienta: configura los builds de la CD, con la versión fijada; se baja aparte (tarball oficial con su `sha256`) y no se distribuye (ADR-0041) |
| [Wine](https://www.winehq.org) | LGPL-2.1-or-later | Herramienta: corre en Linux los tests de Windows; sale de los paquetes de la imagen de la CD y no se distribuye (ADR-0041) |
| [Xvfb](https://www.x.org) (X.Org) | MIT | Herramienta: la pantalla virtual de esos tests; sale de los paquetes de la imagen de la CD y no se distribuye (ADR-0041) |
| [Vulkan-ValidationLayers](https://github.com/KhronosGroup/Vulkan-ValidationLayers) | Apache-2.0 | Revisa cada llamada a Vulkan en los builds de desarrollo (`debug`) y en sus tests; no se distribuye (ADR-0005) |
| [shaderc](https://github.com/google/shaderc) | Apache-2.0 | Herramienta: `glslc` compila los shaders a SPIR-V en el build; no se distribuye (ADR-0006) |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | Apache-2.0 | Herramienta: `spirv-val` valida los shaders compilados en los builds de `debug`; no se distribuye (ADR-0006) |
