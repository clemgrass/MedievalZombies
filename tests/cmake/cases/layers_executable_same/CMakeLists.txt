cmake_minimum_required(VERSION 3.29)
project(layers_executable_same LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH ${MZ_CMAKE_DIR})
include(mz_module)

# Un ejecutable sí puede enlazar una biblioteca de su propia capa.
mz_add_module(game_simulation LAYER game
    SOURCES ../common/placeholder.cpp
)
mz_add_module(game LAYER game EXECUTABLE
    SOURCES main.cpp
    PRIVATE_DEPS game_simulation
)
