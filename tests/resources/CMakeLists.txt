# Los *_linux_test.cpp prueban algo que en Windows no existe; cada uno dice qué.
set(linux_tests)
if(NOT WIN32)
    set(linux_tests loader_linux_test.cpp)
endif()

mz_add_test_suite(resources
    SOURCES
        ${linux_tests}
        loader_test.cpp
    DEPS engine_resources
)

# Los archivos que escriben los tests.
set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/output)
file(MAKE_DIRECTORY ${output_dir})
target_compile_definitions(tests_resources PRIVATE MZ_RESOURCES_OUTPUT="${output_dir}")

# Los modelos del juego, cocinados por el build: sueltos y en el paquete, que va dentro del
# ejecutable como en el juego de Release.
add_dependencies(tests_resources assets)
mz_embed_package(tests_resources ${PROJECT_BINARY_DIR}/assets/game.mzpak)

# El ejemplo del diagrama de la carga: el test lo escribe en el build y lo compara con la copia
# del repo, que solo lee (docs/diagramas/README.md).
target_compile_definitions(tests_resources PRIVATE
    MZ_DIAGRAM_EXAMPLES_DIR="${CMAKE_CURRENT_BINARY_DIR}/diagramas"
    MZ_DIAGRAMS_DIR="${PROJECT_SOURCE_DIR}/docs/resources/diagramas")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/diagramas")
