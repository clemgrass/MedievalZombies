# Gráficos

Decisiones e investigación del renderer propio: API gráfica, pipeline de render,
iluminación, sombras, materiales y todo lo que dibuja el juego en pantalla.

**Estado:** ADR-0005 aceptado (Vulkan 1.3). ADR-0022 aceptado (pipeline de render).
ADR-0025 aceptado (VFX y partículas).
Investigación: [`research/api-grafica.md`](research/api-grafica.md),
[`research/pipeline-de-render.md`](research/pipeline-de-render.md) y
[`research/prototipo-de-vfx.md`](research/prototipo-de-vfx.md).

**Código:** `engine/gpu` (Vulkan: dispositivo, swapchain, frames en vuelo y memoria) y
`engine/renderer` (la imagen de 640×360 y su salida a la ventana).

- [`adr/`](adr/): ADRs del área.
- [`research/`](research/): notas largas de investigación y resúmenes de papers.
- [`diagramas/`](diagramas/README.md): los diagramas de `engine/gpu` y del renderer, tal
  como están construidos (el frame mínimo y la subida a la GPU).
