include(mz_testing)

add_subdirectory(support)
add_subdirectory(platform)
add_subdirectory(gpu)
add_subdirectory(core)
add_subdirectory(input)
add_subdirectory(resources)
add_subdirectory(slicing)
add_subdirectory(renderer)
add_subdirectory(game)
add_subdirectory(toolchain)
add_subdirectory(regression)
add_subdirectory(tools)
# Los del build y los de las herramientas usan Blender, glslc y clang-tidy: con lo ya cocinado,
# que es cuando no están, solo quedan los de C++.
if(NOT MZ_COOKED_DIR)
    add_subdirectory(cmake)
    add_subdirectory(tooling)
endif()

# Las carpetas con la meta del 100 % en líneas y ramas: el core y las zonas
# con TDD. Esta es la única lista; cada zona nueva con TDD se suma aquí en su ticket.
mz_add_coverage_target(
    GOAL
        engine/core
        engine/gpu
        engine/input
        engine/platform
        engine/renderer
        engine/resources
        engine/slicing
        game/simulation
        tools/cooker/include
        tools/cooker/src
    # La cobertura se mide en Linux, y estos solo se compilan para Windows. Los ejecutan los mismos
    # tests de platform, bajo Wine, pero ahí nadie cuenta qué líneas les faltan: al cambiar uno, hay
    # que mirar a mano que cada camino tenga su test. Hoy no lo tienen tres, que un test no sabe
    # provocar: que Windows no diga la ruta del propio .exe, que una lectura termine bien sin traer
    # nada, y la segunda vuelta de una lectura de más de 1 GiB.
    UNMEASURED
        engine/platform/src/embedded_package_windows.cpp
        engine/platform/src/file_windows.cpp
        engine/platform/src/memory_windows.cpp
)
