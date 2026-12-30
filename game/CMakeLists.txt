mz_add_module(game LAYER game EXECUTABLE
    SOURCES src/main.cpp
    PRIVATE_DEPS engine_platform engine_core engine_gpu engine_renderer
)
mz_embed_shaders(game HEADER embedded_shaders.h NAMESPACE mz::game
    checkerboard.frag
    fullscreen.vert
)
