mz_add_test_suite(renderer
    SOURCES
        # El loader falso y los helpers de Vulkan son los de los tests de gpu.
        ../gpu/fake_loader.cpp
        frame_diagram_test.cpp
        mesh_pass_test.cpp
        placement_test.cpp
        window_blit_test.cpp
    # platform, como en el juego: carga el loader y abre la ventana offscreen.
    DEPS engine_renderer engine_platform
)
target_include_directories(tests_renderer PRIVATE ../gpu)

# Los shaders del juego, compilados por el build.
target_compile_definitions(tests_renderer PRIVATE
    MZ_COMPILED_SHADERS="${PROJECT_BINARY_DIR}/shaders")
add_dependencies(tests_renderer shaders)

# El poste de M3, cocinado por el build.
target_compile_definitions(tests_renderer PRIVATE
    MZ_COOKED_MODELS="${PROJECT_BINARY_DIR}/assets/models")
add_dependencies(tests_renderer assets)

# El ejemplo del diagrama del frame: el test lo escribe en el build y lo compara con la copia del
# repo, que solo lee (docs/diagramas/README.md).
target_compile_definitions(tests_renderer PRIVATE
    MZ_DIAGRAM_EXAMPLES_DIR="${CMAKE_CURRENT_BINARY_DIR}/diagramas"
    MZ_DIAGRAMS_DIR="${PROJECT_SOURCE_DIR}/docs/graphics/diagramas")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/diagramas")
