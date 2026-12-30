# Los shaders del juego. Cada uno queda compilado en la misma ruta dentro del build:
# shaders/fullscreen.vert → <build>/shaders/fullscreen.vert.spv.
mz_compile_shaders(shaders
    checkerboard.frag
    fullscreen.vert
    mesh.frag
    mesh.vert
)
