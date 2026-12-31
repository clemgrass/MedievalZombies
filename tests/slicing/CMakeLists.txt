mz_add_test_suite(slicing
    SOURCES
        allocation_test.cpp
        cap_test.cpp
        classify_test.cpp
        contours_test.cpp
        cut_test.cpp
        diagram_test.cpp
        piece_cache_test.cpp
        piece_store_test.cpp
        pieces_test.cpp
        section_test.cpp
        slice_request_test.cpp
        slicing_property_test.cpp
        split_test.cpp
        triangulate_test.cpp
    DEPS engine_slicing
)

# Las pruebas de propiedades también cortan el poste de M3, cocinado por el build.
target_compile_definitions(tests_slicing PRIVATE
    MZ_COOKED_MODELS="${PROJECT_BINARY_DIR}/assets/models")
add_dependencies(tests_slicing assets)

# El ejemplo del diagrama del corte: el test lo escribe en el build y lo compara con la copia
# del repo, que solo lee (docs/diagramas/README.md).
target_compile_definitions(tests_slicing PRIVATE
    MZ_DIAGRAM_EXAMPLES_DIR="${CMAKE_CURRENT_BINARY_DIR}/diagramas"
    MZ_DIAGRAMS_DIR="${PROJECT_SOURCE_DIR}/docs/slicing/diagramas")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/diagramas")
