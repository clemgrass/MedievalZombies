mz_add_test_suite(platform
    SOURCES
        context_test.cpp
        file_test.cpp
        input_test.cpp
        key_test.cpp
        memory_test.cpp
        message_box_test.cpp
        vulkan_test.cpp
        window_test.cpp
    # SDL3 directo: los tests de platform inyectan eventos de SDL y miran sus ventanas.
    DEPS engine_platform SDL3::SDL3
)

# Los archivos que escriben los tests.
set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/output)
file(MAKE_DIRECTORY ${output_dir})
target_compile_definitions(tests_platform PRIVATE MZ_PLATFORM_OUTPUT="${output_dir}")
