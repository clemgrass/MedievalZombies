# Lo que pasa en el juego en cada paso, sin ventana ni GPU: la enlazan el ejecutable y tests/game.
mz_add_module(game_simulation LAYER game
    SOURCES
        src/cutting.cpp
        src/simulation.cpp
    PUBLIC_DEPS engine_core engine_input engine_slicing
)
