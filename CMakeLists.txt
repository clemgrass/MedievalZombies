cmake_minimum_required(VERSION 3.29)

# C entra porque varias dependencias están escritas en C. El ensamblador (ASM), por
# cmake/mz_package_*.S.in, que mete el paquete en el ejecutable.
project(MedievalZombies
    VERSION 0.0.0
    DESCRIPTION "Videojuego 3D con engine propio y corte de mallas en tiempo real"
    LANGUAGES C CXX ASM
)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(mz_module)
include(mz_sdl3)
include(mz_vulkan)
include(mz_tracy)
include(mz_cook)
include(mz_shaders)
include(mz_package)
include(mz_distribution)

# La opción es la de CMake (la que declara su módulo CTest), pero sin ese módulo, que además
# agrega una veintena de targets para subir resultados a un servidor.
option(BUILD_TESTING "Compilar los tests. Apagada, el build no pide GoogleTest" ON)
if(BUILD_TESTING)
    enable_testing()
endif()

add_subdirectory(engine/platform)
add_subdirectory(engine/core)
add_subdirectory(engine/gpu)
add_subdirectory(engine/input)
add_subdirectory(engine/resources)
add_subdirectory(engine/slicing)
add_subdirectory(engine/renderer)
add_subdirectory(game/simulation)
add_subdirectory(game)
# El cocinador va antes que todo lo que cocina assets (mz_cook_blend necesita el target). Con los
# assets ya cocinados, solo lo usan sus tests.
if(NOT MZ_COOKED_DIR OR BUILD_TESTING)
    add_subdirectory(tools/third_party)
    add_subdirectory(tools/cooker)
endif()
add_subdirectory(assets)
add_subdirectory(shaders)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
