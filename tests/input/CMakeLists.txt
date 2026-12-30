mz_add_test_suite(input
    SOURCES
        action_map_test.cpp
        analog_test.cpp
        diagram_test.cpp
        pending_input_test.cpp
        press_buffer_test.cpp
        raw_trace_test.cpp
        triggers_test.cpp
    DEPS engine_input
)

# El ejemplo del diagrama del reparto: el test lo escribe en el build y lo compara con la copia
# del repo, que solo lee (docs/diagramas/README.md).
target_compile_definitions(tests_input PRIVATE
    MZ_DIAGRAM_EXAMPLES_DIR="${CMAKE_CURRENT_BINARY_DIR}/diagramas"
    MZ_DIAGRAMS_DIR="${PROJECT_SOURCE_DIR}/docs/input/diagramas")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/diagramas")
