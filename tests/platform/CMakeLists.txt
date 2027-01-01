# Los *_linux_test.cpp prueban algo que en Windows no existe; cada uno dice qué.
set(linux_tests)
if(NOT WIN32)
    set(linux_tests
        elf_package_linux_test.cpp
        message_box_linux_test.cpp
        raw_mouse_linux_test.cpp
    )
endif()

mz_add_test_suite(platform
    SOURCES
        ${linux_tests}
        context_test.cpp
        embedded_package_test.cpp
        file_test.cpp
        input_test.cpp
        key_test.cpp
        memory_test.cpp
        pe_package_test.cpp
        vulkan_test.cpp
        window_test.cpp
    # SDL3 directo: los tests de platform inyectan eventos de SDL y miran sus ventanas.
    DEPS engine_platform SDL3::SDL3
)
# Los headers internos de platform: pe_package.h no es parte de su interfaz.
target_include_directories(tests_platform PRIVATE ${PROJECT_SOURCE_DIR}/engine/platform/src)

# Los archivos que escriben los tests.
set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/output)
file(MAKE_DIRECTORY ${output_dir})
target_compile_definitions(tests_platform PRIVATE MZ_PLATFORM_OUTPUT="${output_dir}")

# Lo que busca embedded_package_test.cpp en su propio ejecutable. No es un paquete de verdad:
# platform no mira qué hay adentro.
set(embedded_file ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/embedded.txt)
mz_embed_package(tests_platform ${embedded_file})
target_compile_definitions(tests_platform PRIVATE MZ_EMBEDDED_FILE="${embedded_file}")
