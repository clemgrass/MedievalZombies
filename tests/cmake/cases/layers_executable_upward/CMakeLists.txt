cmake_minimum_required(VERSION 3.29)
project(layers_executable_upward LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH ${MZ_CMAKE_DIR})
include(mz_module)

# Ser un ejecutable no deja enlazar hacia arriba.
mz_add_module(engine_gpu LAYER gpu
    SOURCES ../common/placeholder.cpp
)
mz_add_module(core_viewer LAYER core EXECUTABLE
    SOURCES ../common/placeholder.cpp
    PRIVATE_DEPS engine_gpu
)
