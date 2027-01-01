# Prueba un build que usa lo que ya cocinó otro (cmake/mz_cooked.cmake). Cada caso arma en
# WORK_DIR un proyecto mínimo con las mismas funciones que el proyecto real, mz_cook_blend y
# mz_compile_shaders, y una carpeta con los archivos ya hechos.
#
# Blender y glslc se dan con una ruta que no existe: si el build los buscara o los corriera,
# fallaría.
#
# Se llama con `cmake -DMZ_CMAKE_DIR=<cmake/> -DWORK_DIR=<carpeta> -DGENERATOR=<generador>
# -DMAKE_PROGRAM=<ninja> -DMODE=<caso> -P run_cooked_case.cmake`. Los casos:
#
#   copies    el .mzasset, el .glb y el .spv quedan en la misma ruta que si los hubiera hecho
#             este build, y cambiar uno lo copia otra vez.
#   missing   si falta uno, la configuración falla y dice cuál.

file(REMOVE_RECURSE ${WORK_DIR})

set(source_dir ${WORK_DIR}/src)
set(build_dir ${WORK_DIR}/build)
set(cooked_dir ${WORK_DIR}/cocinado)

file(WRITE ${source_dir}/CMakeLists.txt "\
cmake_minimum_required(VERSION 3.29)
project(cooked_case NONE)
list(APPEND CMAKE_MODULE_PATH \${MZ_CMAKE_DIR})
include(mz_cook)
include(mz_shaders)
add_subdirectory(assets)
")
file(WRITE ${source_dir}/assets/CMakeLists.txt "\
mz_cook_blend(assets models/room.blend)
mz_compile_shaders(shaders mesh.vert)
")
file(WRITE ${cooked_dir}/assets/models/room.mzasset "asset")
file(WRITE ${cooked_dir}/assets/models/room.glb "glb")
if(NOT MODE STREQUAL "missing")
    file(WRITE ${cooked_dir}/assets/mesh.vert.spv "spv")
endif()

execute_process(
    COMMAND ${CMAKE_COMMAND}
        -S ${source_dir}
        -B ${build_dir}
        -G ${GENERATOR}
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_BUILD_TYPE=Release
        -DMZ_CMAKE_DIR=${MZ_CMAKE_DIR}
        -DMZ_COOKED_DIR=${cooked_dir}
        -DMZ_BLENDER=/no/existe/blender
        -DMZ_GLSLC=/no/existe/glslc
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
)

if(MODE STREQUAL "missing")
    if(result EQUAL 0)
        message(FATAL_ERROR "La configuración pasó sin un archivo que necesita.")
    endif()
    message("${output}")
    return()
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "La configuración falló:\n${output}")
endif()

function(build)
    execute_process(
        COMMAND ${CMAKE_COMMAND} --build ${build_dir}
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output
        RESULT_VARIABLE result
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "La compilación falló:\n${output}")
    endif()
endfunction()

function(expect_content relative expected)
    if(NOT EXISTS ${build_dir}/${relative})
        message(FATAL_ERROR "El build no dejó ${relative}.")
    endif()
    file(READ ${build_dir}/${relative} content)
    if(NOT content STREQUAL expected)
        message(FATAL_ERROR "${relative} dice '${content}', y tenía que decir '${expected}'.")
    endif()
endfunction()

build()
expect_content(assets/models/room.mzasset "asset")
expect_content(assets/models/room.glb "glb")
expect_content(assets/mesh.vert.spv "spv")

file(WRITE ${cooked_dir}/assets/mesh.vert.spv "nuevo")
build()
expect_content(assets/mesh.vert.spv "nuevo")
