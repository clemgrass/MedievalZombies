# Tests de las herramientas de análisis estático, de los chequeos del subconjunto de C++,
# de la decisión de qué cambió un PR (changes.sh), de la meta de cobertura y del
# instalador de Blender.
# Corren los mismos scripts de tools/ci/ que usa la CI sobre los fixtures de fixtures/,
# que rompen una regla a propósito o la cumplen, o sobre un repo falso armado por el caso
# (los de Blender, con un mirror falso y sin red).
#
# Los casos que deben fallar tienen que fallar por el motivo esperado. Casi todos lo
# verifican con PASS_REGULAR_EXPRESSION, como en tests/cmake/. CTest ignora entonces el
# código de salida, así que los casos donde ese código es lo que se prueba lo comprueban en
# su propio script (run_check_fails_case.cmake y run_no_files_case.cmake).

set(tools_dir ${PROJECT_SOURCE_DIR}/tools/ci)
set(fixtures ${CMAKE_CURRENT_SOURCE_DIR}/fixtures)

function(mz_tooling_test test_name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "EXPECT" "COMMAND")
    add_test(NAME ${test_name} COMMAND ${arg_COMMAND})
    set_tests_properties(${test_name} PROPERTIES LABELS tooling)
    if(arg_EXPECT)
        set_tests_properties(${test_name} PROPERTIES PASS_REGULAR_EXPRESSION "${arg_EXPECT}")
    endif()
endfunction()

# Formato: el chequeo encuentra el archivo mal formateado, y --fix lo arregla.
foreach(mode IN ITEMS detect fix)
    set(command ${CMAKE_COMMAND}
        -DSCRIPT=${tools_dir}/format.sh
        -DFIXTURE=${fixtures}/unformatted.cpp
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/format_${mode}
        -DMODE=${mode}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/run_format_case.cmake)
    if(mode STREQUAL "detect")
        mz_tooling_test(tooling.format.detect COMMAND ${command}
            EXPECT "unformatted\\.cpp:.*error: code should be clang-formatted")
    else()
        mz_tooling_test(tooling.format.fix COMMAND ${command})
    endif()
endforeach()

# Subconjunto de C++: cada regla falla con el mensaje que cita su decisión, y un archivo
# que solo nombra las reglas en comentarios pasa.
mz_tooling_test(tooling.subset.shared_ptr
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/shared_ptr.cpp
    EXPECT "shared_ptr\\.cpp:4: .*ADR-0009, Decisión 6")
mz_tooling_test(tooling.subset.coroutine
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/coroutine.cpp
    EXPECT "coroutine\\.cpp:8: .*ADR-0009, Decisión 7")
mz_tooling_test(tooling.subset.clean
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/subset_clean.cpp
    EXPECT "Archivos revisados: 1\n")

# El código de salida es lo que pone el job en rojo: una violación y un archivo que no se
# puede leer salen con error, además de imprimirlo.
function(mz_subset_fails_test test_name file expected)
    mz_tooling_test(${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DSCRIPT=${tools_dir}/cpp-subset.sh
            -DFILE=${file}
            -DEXPECT=${expected}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_check_fails_case.cmake)
endfunction()

mz_subset_fails_test(tooling.subset.violation_exit_code ${fixtures}/shared_ptr.cpp
    "shared_ptr\\.cpp:4: ")
mz_subset_fails_test(tooling.subset.unreadable_file ${fixtures}/no_existe.cpp
    "No se puede leer .*no_existe\\.cpp")

# Regresión de https://github.com/clemgrass/MedievalZombies/issues/183: sin nada que
# revisar, los dos chequeos fallan y dicen por qué. Si git no puede leer el repo, con su
# error, y si no hay ningún archivo versionado, con uno propio.
function(mz_no_files_test test_name script mode expected)
    mz_tooling_test(${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DSCRIPT=${tools_dir}/${script}
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${test_name}
            -DMODE=${mode}
            -DEXPECT=${expected}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_no_files_case.cmake)
endfunction()

mz_no_files_test(tooling.format.git_fails format.sh git_fails "not a git repository")
mz_no_files_test(tooling.format.empty_repo format.sh empty_repo
    "No hay ningún archivo de C\\+\\+ versionado")
mz_no_files_test(tooling.subset.git_fails cpp-subset.sh git_fails "not a git repository")
mz_no_files_test(tooling.subset.empty_repo cpp-subset.sh empty_repo
    "No hay ningún archivo de C\\+\\+ versionado")

# SDL: solo se incluye en los .cpp de platform y en sus tests, y su renderer y su API
# gráfica no se usan en ningún lado. Los casos por carpeta ponen el mismo fixture en
# distintas rutas de un repo falso.
mz_tooling_test(tooling.subset.sdl_outside_platform
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/sdl_outside_platform.cpp
    EXPECT "sdl_outside_platform\\.cpp:4: SDL solo se incluye en engine/platform/src")
mz_tooling_test(tooling.subset.sdl_renderer
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/sdl_renderer.cpp
    EXPECT "sdl_renderer\\.cpp:4: SDL_GPU y SDL_Renderer están prohibidos")

function(mz_subset_path_test test_name fixture relative_path)
    mz_tooling_test(${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DSCRIPT=${tools_dir}/cpp-subset.sh
            -DFIXTURE=${fixtures}/${fixture}
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${test_name}
            -DRELATIVE_PATH=${relative_path}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_subset_path_case.cmake
        ${ARGN})
endfunction()

# Un header público de platform lo incluye el resto del engine: no puede traer SDL.
mz_subset_path_test(tooling.subset.sdl_platform_public_header
    sdl_outside_platform.cpp engine/platform/include/mz/platform/leak.h
    EXPECT "leak\\.h:4: SDL solo se incluye en engine/platform/src")
mz_subset_path_test(tooling.subset.sdl_platform_source
    sdl_outside_platform.cpp engine/platform/src/leak.cpp)
mz_subset_path_test(tooling.subset.sdl_platform_tests
    sdl_outside_platform.cpp tests/platform/leak_test.cpp)

# Windows: solo platform sabe que existe, y lo que los tests le preguntan por su cuenta.
mz_tooling_test(tooling.subset.windows_include
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/windows_outside_platform.cpp
    EXPECT "windows_outside_platform\\.cpp:4: Windows solo se nombra en engine/platform/src")
mz_tooling_test(tooling.subset.windows_macro
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/windows_outside_platform.cpp
    EXPECT "windows_outside_platform\\.cpp:6: Windows solo se nombra en engine/platform/src")
mz_subset_path_test(tooling.subset.windows_platform_public_header
    windows_outside_platform.cpp engine/platform/include/mz/platform/leak.h
    EXPECT "leak\\.h:4: Windows solo se nombra en engine/platform/src")
mz_subset_path_test(tooling.subset.windows_platform_source
    windows_outside_platform.cpp engine/platform/src/leak.cpp)
mz_subset_path_test(tooling.subset.windows_test_support
    windows_outside_platform.cpp tests/support/src/system_windows.cpp)

# Tracy: el engine usa las macros de mz/core/zone.h, el único archivo que lo nombra.
mz_tooling_test(tooling.subset.tracy_include
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/tracy_outside_zone.cpp
    EXPECT "tracy_outside_zone\\.cpp:4: Tracy solo se nombra en mz/core/zone\\.h")
mz_tooling_test(tooling.subset.tracy_macro
    COMMAND bash ${tools_dir}/cpp-subset.sh ${fixtures}/tracy_outside_zone.cpp
    EXPECT "tracy_outside_zone\\.cpp:6: Tracy solo se nombra en mz/core/zone\\.h")

# Las zonas en los binarios (zones.sh). Un build con la traza no es ni release ni
# relwithdebinfo: le sobra la traza y le faltan las zonas, así que los dos chequeos tienen que
# fallar sobre él. Que pasen sobre los suyos lo comprueba build.sh en la CI.
function(mz_zones_fails_test name preset expected)
    mz_tooling_test(tooling.zones.${name}
        COMMAND ${CMAKE_COMMAND}
            -DSCRIPT=${tools_dir}/zones.sh
            -DPRESET=${preset}
            -DFILE=${PROJECT_BINARY_DIR}
            -DEXPECT=${expected}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_check_fails_case.cmake)
endfunction()

if(MZ_FUNCTION_TRACE)
    mz_zones_fails_test(release_fails release "libengine_core\\.a: .*trace_function")
    mz_zones_fails_test(relwithdebinfo_fails relwithdebinfo
        "engine_slicing: [1-9][0-9]* MZ_ZONE en el código y 0 zonas en el binario")
endif()
# Lo mismo con el registro de CVars, que en release no existe.
if(MZ_CVARS)
    mz_zones_fails_test(release_fails_with_cvars release "libengine_core\\.a: .*cvar_registry")
endif()

# Qué cambió un PR: de esta decisión dependen los jobs que la CI salta, y un salto cuenta
# como éxito. Cada caso es un repo git temporal donde el PR agrega un solo archivo.
function(mz_changes_test test_name changed_file expected)
    mz_tooling_test(${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DSCRIPT=${tools_dir}/changes.sh
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${test_name}
            -DCHANGED_FILE=${changed_file}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_changes_case.cmake
        EXPECT "${expected}")
endfunction()

mz_changes_test(tooling.changes.docs_only docs/notas.md "code=false")
mz_changes_test(tooling.changes.engine engine/core/a.cpp "code=true")
# Un C++ fuera de las carpetas de código también cuenta: el formato revisa todo el C++.
mz_changes_test(tooling.changes.cpp_elsewhere tools/otra/a.cpp "code=true")
# La lista de supresiones de LSan no es C++, pero va compilada en cada ejecutable de debug.
mz_changes_test(tooling.changes.lsan_suppressions tools/sanitizers/lsan.supp "code=true")
# El script que exporta los .blend corre dentro del build.
mz_changes_test(tooling.changes.blender_script tools/blender/export_glb.py "code=true")
# Un .blend no es código, pero el build lo exporta y lo cocina, y uno roto lo hace fallar.
mz_changes_test(tooling.changes.asset assets/models/a.blend "code=true")
# Tampoco un shader: glslc lo compila en el build.
mz_changes_test(tooling.changes.shader shaders/a.frag "code=true")
# Los scripts de la CD: los prueban los tests de debug.
mz_changes_test(tooling.changes.cd_script tools/cd/install-cmake.sh "code=true")
# Sin base (un push a main), todo cuenta como cambiado.
mz_tooling_test(tooling.changes.no_base
    COMMAND bash ${tools_dir}/changes.sh
    EXPECT "code=true")

# La meta de cobertura del 100 %: cada falta en una carpeta con meta se informa con su
# archivo y su línea, y lo que está fuera de la meta no cuenta. Los reportes lcov son
# fixtures escritos a mano, sobre el árbol falso de fixtures/coverage/.
# UNMEASURED es el archivo que la meta declara como no medido.
function(mz_coverage_goal_test test_name lcov)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "UNMEASURED" "")
    mz_tooling_test(${test_name}
        COMMAND ${CMAKE_COMMAND}
            -DMZ_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
            -DTREE=${fixtures}/coverage
            -DLCOV=${fixtures}/coverage/${lcov}
            -DGOAL=engine/core
            -DUNMEASURED=${arg_UNMEASURED}
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${test_name}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_coverage_goal_case.cmake
        ${arg_UNPARSED_ARGUMENTS})
endfunction()

mz_coverage_goal_test(tooling.coverage.complete complete.lcov)
mz_coverage_goal_test(tooling.coverage.uncovered_line uncovered_line.lcov
    EXPECT "engine/core/src/math\\.cpp:3: línea sin cubrir")
mz_coverage_goal_test(tooling.coverage.untaken_branch untaken_branch.lcov
    EXPECT "engine/core/src/math\\.cpp:2: la condición 2 nunca fue falsa")
mz_coverage_goal_test(tooling.coverage.unevaluated_branch unevaluated_branch.lcov
    EXPECT "engine/core/src/math\\.cpp:2: la condición 1 nunca fue verdadera")
mz_coverage_goal_test(tooling.coverage.missing_file missing_file.lcov
    EXPECT "engine/core/src/math\\.cpp: no está en el reporte")
# El mismo reporte, con el archivo declarado: no es una falta.
mz_coverage_goal_test(tooling.coverage.unmeasured_file missing_file.lcov
    UNMEASURED engine/core/src/math.cpp)
# Declarar uno que sí se mide no esconde nada: es una falta.
mz_coverage_goal_test(tooling.coverage.unmeasured_but_reported complete.lcov
    UNMEASURED engine/core/src/math.cpp
    EXPECT "engine/core/src/math\\.cpp: está entre los que no se miden, pero el reporte lo mide")

# Blender por su tarball: un sha256 distinto hace fallar la instalación, la segunda corrida
# usa la caché, y el job falla si el binario no es la versión fijada. Sin red: el tarball
# es falso y se sirve desde un mirror local.
function(mz_blender_test mode)
    mz_tooling_test(tooling.blender.${mode}
        COMMAND ${CMAKE_COMMAND}
            -DTOOLS_DIR=${tools_dir}
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/blender_${mode}
            -DMODE=${mode}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_blender_case.cmake
        ${ARGN})
endfunction()

mz_blender_test(cache)
mz_blender_test(stale_marker)
mz_blender_test(bad_sha256
    EXPECT "El sha256 de blender-5\\.2\\.2-linux-x64\\.tar\\.xz no coincide")
mz_blender_test(wrong_version
    EXPECT "Se esperaba Blender 5\\.2\\.2 y el binario dice: Blender 5\\.2\\.3 LTS")

# El CMake de la CD, también por su tarball, y también sin red.
foreach(mode IN ITEMS installs bad_sha256)
    set(command ${CMAKE_COMMAND}
        -DTOOLS_DIR=${PROJECT_SOURCE_DIR}/tools
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/install_cmake_${mode}
        -DMODE=${mode}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/run_install_cmake_case.cmake)
    if(mode STREQUAL "bad_sha256")
        mz_tooling_test(tooling.cd_cmake.${mode} COMMAND ${command}
            EXPECT "El sha256 de cmake-4\\.4\\.4-linux-x86_64\\.tar\\.gz no coincide")
    else()
        mz_tooling_test(tooling.cd_cmake.${mode} COMMAND ${command})
    endif()
endforeach()

# clang-tidy: prueba la configuración del repo, no solo que la herramienta corre.
find_program(MZ_CLANG_TIDY clang-tidy)
if(NOT MZ_CLANG_TIDY)
    message(WARNING "No se encontró clang-tidy: los tests tooling.tidy.* no se registran.")
    return()
endif()

function(mz_tidy_test test_name fixture)
    mz_tooling_test(${test_name}
        COMMAND ${MZ_CLANG_TIDY} --config-file=${PROJECT_SOURCE_DIR}/.clang-tidy
            ${fixtures}/${fixture} -- -std=c++20 -fno-exceptions -fno-rtti
        ${ARGN})
endfunction()

mz_tidy_test(tooling.tidy.naming_type tidy_naming.cpp
    EXPECT "invalid case style for class 'MeshSlicer' \\[readability-identifier-naming,-warnings-as-errors\\]")
mz_tidy_test(tooling.tidy.naming_private_member tidy_naming.cpp
    EXPECT "invalid case style for member 'count' \\[readability-identifier-naming,-warnings-as-errors\\]")
mz_tidy_test(tooling.tidy.naming_public_member tidy_naming.cpp
    EXPECT "invalid case style for member 'x' \\[readability-identifier-naming,-warnings-as-errors\\]")
mz_tidy_test(tooling.tidy.bugprone tidy_bugprone.cpp
    EXPECT "\\[bugprone-use-after-move,-warnings-as-errors\\]")
mz_tidy_test(tooling.tidy.clean tidy_clean.cpp)

# El script con un nombre que no lleva ningún archivo, sobre la base de compilación de este build:
# no puede pasar en verde sin revisar nada.
mz_tooling_test(tooling.tidy.no_files
    COMMAND ${CMAKE_COMMAND}
        -DSCRIPT=${tools_dir}/clang-tidy.sh
        -DPRESET=${PROJECT_BINARY_DIR}
        -DFILE=no_existe
        -DEXPECT=coincide
        -P ${CMAKE_CURRENT_SOURCE_DIR}/run_check_fails_case.cmake)
