# Prueba la compilación de shaders del build (cmake/mz_shaders.cmake). Cada caso arma en
# WORK_DIR un proyecto mínimo con dos shaders, que usa la misma función mz_compile_shaders
# que el proyecto real:
#
#   shaders/tinted.frag   incluye common.glsl
#   shaders/plain.vert    no incluye nada
#
# Se llama con `cmake -DMZ_CMAKE_DIR=<cmake/> -DGLSLC=<glslc> -DWORK_DIR=<carpeta>
# -DGENERATOR=<generador> -DMAKE_PROGRAM=<ninja> -DMODE=<caso> -P run_shader_case.cmake`.
# Los casos:
#
#   compiles          los dos shaders quedan como SPIR-V 1.6, sin temporales.
#   incremental       compilar otra vez no hace nada; tocar common.glsl recompila solo
#                     tinted.frag, y tocar plain.vert, solo plain.vert.
#   error             un shader con un error hace fallar el build con el mensaje de glslc, y
#                     el .spv anterior queda como estaba.
#   warning           un warning también lo hace fallar.
#   invalid_spirv     en Debug, un .spv inválido hace fallar el build con el mensaje de
#                     spirv-val, y no queda en la carpeta de los shaders.
#   embedded          un .spv queda como un .cpp con sus mismas palabras de 32 bits.
#   release           en Release no corre spirv-val, y el .spv no guarda la ruta del fuente.
#   missing_glslc     sin glslc, la configuración falla y dice qué instalar.
#   missing_validator en Debug, lo mismo sin spirv-val.
#
# Los casos que deben fallar muestran la salida, y su test la reconoce con
# PASS_REGULAR_EXPRESSION. Lo que el caso revisa por su cuenta falla con FATAL_ERROR.

file(REMOVE_RECURSE ${WORK_DIR})

set(source_dir ${WORK_DIR}/src)
set(build_dir ${WORK_DIR}/build)
set(tinted ${build_dir}/shaders/tinted.frag.spv)
set(plain ${build_dir}/shaders/plain.vert.spv)

file(WRITE ${source_dir}/CMakeLists.txt "\
cmake_minimum_required(VERSION 3.29)
project(shader_case NONE)
list(APPEND CMAKE_MODULE_PATH \${MZ_CMAKE_DIR})
include(mz_shaders)
mz_compile_shaders(shaders shaders/tinted.frag shaders/plain.vert)
")
file(WRITE ${source_dir}/shaders/common.glsl "\
vec3 tint(vec3 color) { return color * 0.5; }
")
file(WRITE ${source_dir}/shaders/tinted.frag "\
#version 460
#include \"common.glsl\"
layout(location = 0) out vec4 color;
void main() { color = vec4(tint(vec3(1.0)), 1.0); }
")
file(WRITE ${source_dir}/shaders/plain.vert "\
#version 460
void main() { gl_Position = vec4(0.0); }
")

# Configura el proyecto mínimo con `build_type`. Los argumentos extra van a CMake.
function(configure build_type)
    execute_process(
        COMMAND ${CMAKE_COMMAND}
            -S ${source_dir}
            -B ${build_dir}
            -G ${GENERATOR}
            -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
            -DCMAKE_BUILD_TYPE=${build_type}
            -DMZ_CMAKE_DIR=${MZ_CMAKE_DIR}
            ${ARGN}
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output
        RESULT_VARIABLE result
    )
    set(output "${output}" PARENT_SCOPE)
    set(result "${result}" PARENT_SCOPE)
endfunction()

function(expect_configured)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "La configuración falló:\n${output}")
    endif()
endfunction()

function(build)
    execute_process(
        COMMAND ${CMAKE_COMMAND} --build ${build_dir}
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output
        RESULT_VARIABLE result
    )
    set(output "${output}" PARENT_SCOPE)
    set(result "${result}" PARENT_SCOPE)
endfunction()

function(expect_built)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "La compilación falló:\n${output}")
    endif()
endfunction()

function(expect_build_failure)
    if(result EQUAL 0)
        message(FATAL_ERROR "El build tenía que fallar, y salió con 0:\n${output}")
    endif()
endfunction()

# Un programa falso, para lo que la herramienta real no hace si se la usa bien.
function(write_program path content)
    file(WRITE ${path} "#!/usr/bin/env bash\n${content}\n")
    file(CHMOD ${path} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endfunction()

if(MODE STREQUAL "compiles")
    configure(Debug)
    expect_configured()
    build()
    expect_built()
    # Las dos primeras palabras, en little-endian: el número mágico de SPIR-V (0x07230203) y
    # la versión, 1.6 (0x00010600), la de Vulkan 1.3. Sin decirle el destino, glslc escribe 1.0.
    foreach(shader IN ITEMS ${tinted} ${plain})
        if(NOT EXISTS ${shader})
            message(FATAL_ERROR "El build no generó ${shader}:\n${output}")
        endif()
        file(READ ${shader} header LIMIT 8 HEX)
        if(NOT header STREQUAL "0302230700060100")
            message(FATAL_ERROR "${shader} no es SPIR-V 1.6: empieza con ${header}")
        endif()
    endforeach()
    file(GLOB leftovers ${build_dir}/shaders/*.tmp)
    if(leftovers)
        message(FATAL_ERROR "El build dejó temporales: ${leftovers}")
    endif()
endif()

if(MODE STREQUAL "incremental")
    configure(Debug)
    expect_configured()
    build()
    expect_built()

    build()
    expect_built()
    if(NOT output MATCHES "no work to do")
        message(FATAL_ERROR "Sin tocar nada, el build volvió a trabajar:\n${output}")
    endif()

    file(TOUCH ${source_dir}/shaders/common.glsl)
    build()
    expect_built()
    if(NOT output MATCHES "tinted\\.frag" OR output MATCHES "plain\\.vert")
        message(FATAL_ERROR "Tocar common.glsl tenía que recompilar tinted.frag, y solo ese:\n"
            "${output}")
    endif()

    file(TOUCH ${source_dir}/shaders/plain.vert)
    build()
    expect_built()
    if(NOT output MATCHES "plain\\.vert" OR output MATCHES "tinted\\.frag")
        message(FATAL_ERROR "Tocar plain.vert tenía que recompilar plain.vert, y solo ese:\n"
            "${output}")
    endif()
endif()

if(MODE STREQUAL "error")
    configure(Debug)
    expect_configured()
    build()
    expect_built()
    file(SHA256 ${plain} before)

    file(WRITE ${source_dir}/shaders/plain.vert "\
#version 460
void main() { gl_Position = vec3(0.0); }
")
    build()
    expect_build_failure()
    file(SHA256 ${plain} after)
    if(NOT after STREQUAL before)
        message(FATAL_ERROR "El shader con un error cambió el .spv anterior.")
    endif()
    message("${output}")
endif()

if(MODE STREQUAL "warning")
    file(WRITE ${source_dir}/shaders/plain.vert "\
#version 460
#extension GL_NO_EXISTE : enable
void main() { gl_Position = vec4(0.0); }
")
    configure(Debug)
    expect_configured()
    build()
    expect_build_failure()
    message("${output}")
endif()

if(MODE STREQUAL "invalid_spirv")
    # Un glslc que corta su salida: queda la cabecera de SPIR-V, sin el módulo.
    write_program(${WORK_DIR}/falso/glslc "\
${GLSLC} \"$@\" || exit 1
while [[ $1 != -o ]]; do shift; done
truncate -s 20 \"$2\"")
    configure(Debug -DMZ_GLSLC=${WORK_DIR}/falso/glslc)
    expect_configured()
    build()
    expect_build_failure()
    if(EXISTS ${tinted} OR EXISTS ${plain})
        message(FATAL_ERROR "Un .spv inválido quedó en la carpeta de los shaders.")
    endif()
    message("${output}")
endif()

if(MODE STREQUAL "embedded")
    configure(Debug)
    expect_configured()
    build()
    expect_built()
    set(embedded ${WORK_DIR}/plain.vert.cpp)
    execute_process(
        COMMAND ${CMAKE_COMMAND}
            -DINPUT=${plain}
            -DOUTPUT=${embedded}
            -DHEADER=shaders.h
            -DFUNCTION=sample::plain_vert
            -P ${MZ_CMAKE_DIR}/mz_embed_shader.cmake
        COMMAND_ERROR_IS_FATAL ANY
    )
    file(READ ${embedded} code)
    foreach(expected IN ITEMS
            "#include \"shaders.h\"" "std::span<const std::uint32_t> sample::plain_vert()")
        string(FIND "${code}" "${expected}" position)
        if(position EQUAL -1)
            message(FATAL_ERROR "El .cpp no tiene ${expected}:\n${code}")
        endif()
    endforeach()

    # Los bytes de vuelta: cada palabra, dada vuelta, tiene que dar el .spv.
    string(REGEX MATCHALL "0x[0-9a-f]+U" words "${code}")
    if(NOT words MATCHES "^0x07230203U;0x00010600U;")
        message(FATAL_ERROR "El .cpp no empieza como un SPIR-V 1.6:\n${code}")
    endif()
    list(TRANSFORM words REPLACE "^0x(..)(..)(..)(..)U$" "\\4\\3\\2\\1")
    string(JOIN "" bytes ${words})
    file(READ ${plain} original HEX)
    if(NOT bytes STREQUAL original)
        message(FATAL_ERROR "El .cpp no guarda los mismos bytes que ${plain}.")
    endif()
endif()

if(MODE STREQUAL "release")
    # Un spirv-val que siempre falla: si el build lo corriera, no compilaría.
    write_program(${WORK_DIR}/falso/spirv-val "exit 1")
    configure(Release -DMZ_SPIRV_VAL=${WORK_DIR}/falso/spirv-val)
    expect_configured()
    build()
    expect_built()
    foreach(shader IN ITEMS ${tinted} ${plain})
        file(STRINGS ${shader} paths REGEX "shaders/")
        if(paths)
            message(FATAL_ERROR "${shader} guarda la ruta de su fuente: ${paths}")
        endif()
    endforeach()
endif()

# Buscar los programas solo dentro de una carpeta vacía: es como no tenerlos instalados.
file(MAKE_DIRECTORY ${WORK_DIR}/vacia)
set(nothing_installed
    -DCMAKE_FIND_ROOT_PATH=${WORK_DIR}/vacia
    -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=ONLY)

if(MODE STREQUAL "missing_glslc")
    configure(Release ${nothing_installed})
elseif(MODE STREQUAL "missing_validator")
    configure(Debug ${nothing_installed} -DMZ_GLSLC=${GLSLC})
endif()
if(MODE MATCHES "^missing_")
    if(result EQUAL 0)
        message(FATAL_ERROR "La configuración pasó sin una herramienta que necesita.")
    endif()
    message("${output}")
endif()
