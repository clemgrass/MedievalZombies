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
add_subdirectory(cmake)
add_subdirectory(tooling)
add_subdirectory(tools)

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
)
