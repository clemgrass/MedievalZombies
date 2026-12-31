# Casos de prueba del build. Cada caso es un proyecto mínimo en cases/<caso> que usa las
# mismas funciones de cmake/ que el proyecto real. run_case.cmake lo configura y lo
# compila con el mismo compilador y el mismo linker, y muestra toda la salida.
#
# Los casos que deben fallar se verifican con PASS_REGULAR_EXPRESSION: no basta con que
# fallen, tienen que fallar por el motivo esperado.

function(mz_add_cmake_case test_name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "CASE;BUILD_TYPE;OPTION;EXPECT" "")
    if(NOT arg_BUILD_TYPE)
        set(arg_BUILD_TYPE Debug)
    endif()

    add_test(NAME ${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DCASE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/cases/${arg_CASE}
            -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/cases/${test_name}
            -DMZ_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
            -DGENERATOR=${CMAKE_GENERATOR}
            -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DLINKER_TYPE=${CMAKE_LINKER_TYPE}
            -DBUILD_TYPE=${arg_BUILD_TYPE}
            -DCASE_OPTION=${arg_OPTION}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_case.cmake
    )
    set_tests_properties(${test_name} PROPERTIES LABELS cmake)
    if(arg_EXPECT)
        set_tests_properties(${test_name} PROPERTIES PASS_REGULAR_EXPRESSION "${arg_EXPECT}")
    endif()
endfunction()

# Regla de capas: hacia arriba y dentro de la misma capa.
mz_add_cmake_case(cmake.layers.upward CASE layers_upward
    EXPECT "engine_core \\(capa core\\) enlaza con engine_gpu \\(capa gpu\\)")
mz_add_cmake_case(cmake.layers.same_layer CASE layers_same
    EXPECT "engine_slicing \\(capa system\\) enlaza con engine_physics \\(capa system\\)")
mz_add_cmake_case(cmake.layers.manual_link CASE layers_manual_link
    EXPECT "engine_platform \\(capa platform\\) enlaza con engine_core \\(capa core\\)")
# Un ejecutable puede enlazar una biblioteca de su capa, pero no una de más arriba.
mz_add_cmake_case(cmake.layers.executable_same CASE layers_executable_same)
mz_add_cmake_case(cmake.layers.executable_upward CASE layers_executable_upward
    EXPECT "core_viewer \\(capa core\\) enlaza con engine_gpu \\(capa gpu\\)")

# La capa tool, fuera de la pila: una herramienta enlaza solo core y otras herramientas, y
# nada del engine ni del juego enlaza una herramienta.
mz_add_cmake_case(cmake.layers.tool_core CASE layers_tool_core)
mz_add_cmake_case(cmake.layers.tool_lower CASE layers_tool_lower
    EXPECT "tools_cooker \\(capa tool\\) enlaza con engine_platform \\(capa platform\\)")
mz_add_cmake_case(cmake.layers.into_tool CASE layers_into_tool
    EXPECT "game \\(capa game\\) enlaza con tools_cooker \\(capa tool\\)")
mz_add_cmake_case(cmake.layers.into_tool_dep CASE layers_into_tool_dep
    EXPECT "game \\(capa game\\) enlaza con tools_cgltf \\(capa tool\\)")

# Subconjunto de C++. Los mensajes cubren Clang y GCC. GCC cita con comillas tipográficas
# (‘typeid’) si el locale es UTF-8, y con ' en el locale C del contenedor: la regex
# acepta cualquiera de las dos.
mz_add_cmake_case(cmake.flags.no_exceptions CASE no_exceptions
    EXPECT "exceptions disabled|exception handling disabled")
mz_add_cmake_case(cmake.flags.no_rtti CASE no_rtti
    EXPECT "typeid requires -frtti|cannot use .+typeid.+ with .+-fno-rtti")

# Ignorar un result (es [[nodiscard]]) no compila: el error se perdería sin que nadie lo
# mire. Clang lo llama -Wunused-value y GCC, -Wunused-result.
mz_add_cmake_case(cmake.flags.result_nodiscard CASE result_nodiscard
    EXPECT "ignored\\.cpp.*nodiscard.*\\[-Werror(,-W|=)unused-(value|result)\\]")

# == entre floats no compila: se compara con nearly_equal, o con exactly_equal cuando el
# valor exacto es lo que se quiere.
mz_add_cmake_case(cmake.flags.float_equal CASE float_equal
    EXPECT "compared\\.cpp.*\\[-Werror[,=]-?W?float-equal\\]")

# Un warning del código propio rompe el build en las tres configuraciones.
foreach(build_type IN ITEMS Debug RelWithDebInfo Release)
    string(TOLOWER ${build_type} suffix)
    mz_add_cmake_case(cmake.warnings.error_${suffix} CASE warning_is_error
        BUILD_TYPE ${build_type}
        EXPECT "\\[-Werror[,=]")
endforeach()

# Un warning que solo da GCC también rompe el build de GCC. Con Clang ese código compila,
# así que el caso solo existe en el build de GCC (el preset debug-gcc).
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    mz_add_cmake_case(cmake.warnings.gcc_only CASE gcc_only_warning
        EXPECT "shadow\\.cpp.*\\[-Werror=shadow\\]")
endif()

# Una dependencia con warnings compila, porque los warnings son por target. El caso de
# control aplica las mismas banderas en forma global y comprueba que ahí sí falla.
mz_add_cmake_case(cmake.warnings.dependency_isolated CASE dependency_warnings)
mz_add_cmake_case(cmake.warnings.dependency_global_flags CASE dependency_warnings
    OPTION -DMZ_GLOBAL_WARNINGS=ON
    EXPECT "noisy\\.cpp.*\\[-Werror[,=]")

# Los shaders: GLSL a SPIR-V con glslc, y spirv-val en Debug (cmake/mz_shaders.cmake). Los
# casos los arma run_shader_case.cmake, con el mismo glslc que el build.
function(mz_add_shader_case mode)
    add_test(NAME cmake.shaders.${mode}
        COMMAND ${CMAKE_COMMAND}
            -DMZ_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
            -DGLSLC=${MZ_GLSLC}
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/cases/cmake.shaders.${mode}
            -DGENERATOR=${CMAKE_GENERATOR}
            -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
            -DMODE=${mode}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_shader_case.cmake
    )
    set_tests_properties(cmake.shaders.${mode} PROPERTIES LABELS cmake)
    if(ARGN)
        set_tests_properties(cmake.shaders.${mode} PROPERTIES PASS_REGULAR_EXPRESSION "${ARGN}")
    endif()
endfunction()

mz_add_shader_case(compiles)
mz_add_shader_case(incremental)
mz_add_shader_case(error
    "plain\\.vert:2: error: 'assign' :  cannot convert from")
mz_add_shader_case(warning
    "plain\\.vert:2: error: '#extension' : extension not supported: GL_NO_EXISTE")
mz_add_shader_case(invalid_spirv
    "error: line 0: Missing required OpMemoryModel instruction")
mz_add_shader_case(embedded)
mz_add_shader_case(release)
mz_add_shader_case(missing_glslc
    "No se encontró glslc.*shaderc")
mz_add_shader_case(missing_validator
    "No se encontró spirv-val.*spirv-tools")

# Vulkan sin enlazar el loader. Con VK_NO_PROTOTYPES, llamar a una función de Vulkan
# directo no compila: todas pasan por la tabla de engine/gpu. GCC cita el nombre antes del
# mensaje, con comillas que dependen del locale (ver no_rtti).
mz_add_cmake_case(cmake.vulkan.no_prototypes CASE vulkan_no_prototypes
    EXPECT "direct_call\\.cpp.*(undeclared identifier 'vkCreateInstance'|vkCreateInstance.+ was not declared in this scope)")

# Y el ejecutable no carga libvulkan al arrancar: la carga SDL3 en runtime. ldd lista todo
# lo que carga, también lo que piden sus dependencias. PASS pide que ldd haya respondido
# (libc siempre está); FAIL, que libvulkan no aparezca.
add_test(NAME cmake.vulkan.game_does_not_link_libvulkan COMMAND ldd $<TARGET_FILE:game>)
set_tests_properties(cmake.vulkan.game_does_not_link_libvulkan PROPERTIES
    LABELS cmake
    PASS_REGULAR_EXPRESSION "libc\\.so"
    FAIL_REGULAR_EXPRESSION "libvulkan")
