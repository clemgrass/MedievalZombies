mz_add_module(game LAYER game EXECUTABLE
    SOURCES
        src/main.cpp
        src/models.cpp
        src/scene.cpp
    PRIVATE_DEPS engine_platform engine_core engine_gpu engine_renderer engine_resources
)
# Los modelos que lee al arrancar: compilar solo el juego también los cocina.
add_dependencies(game assets)
mz_embed_shaders(game HEADER embedded_shaders.h NAMESPACE mz::game
    mesh.frag
    mesh.vert
)
