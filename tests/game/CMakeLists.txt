# La simulación del juego, sin ventana ni GPU: enlaza su biblioteca, no el ejecutable.
mz_add_test_suite(game
    SOURCES
        allocation_test.cpp
        cutting_test.cpp
        determinism_test.cpp
        diagram_test.cpp
        simulation_test.cpp
    DEPS game_simulation
)
# El cubo de los tests del corte (test_meshes.h).
target_include_directories(tests_game PRIVATE "${PROJECT_SOURCE_DIR}/tests/slicing")

# El poste que corta el juego, cocinado por el build.
target_compile_definitions(tests_game PRIVATE
    MZ_COOKED_MODELS="${PROJECT_BINARY_DIR}/assets/models")
add_dependencies(tests_game assets)

# La parte del juego en el ejemplo del diagrama del corte (docs/diagramas/README.md).
target_compile_definitions(tests_game PRIVATE
    MZ_DIAGRAM_EXAMPLES_DIR="${CMAKE_CURRENT_BINARY_DIR}/diagramas"
    MZ_DIAGRAMS_DIR="${PROJECT_SOURCE_DIR}/docs/slicing/diagramas")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/diagramas")
