# Prueba el ejecutable que se publica (cmake/mz_distribution.cmake) sobre un programa mínimo
# compilado con -g.
#
# Se llama con `cmake -DMZ_CMAKE_DIR=<cmake/> -DWORK_DIR=<carpeta> -DGENERATOR=<generador>
# -DMAKE_PROGRAM=<ninja> -DCXX_COMPILER=<compilador> -DMODE=<caso>
# -P run_distribution_case.cmake`. Los casos:
#
#   splits_symbols   el ejecutable queda sin símbolos y corre, y los suyos quedan al lado, en
#                    un .debug que lleva el mismo nombre.
#   off              sin MZ_DISTRIBUTION, el ejecutable conserva sus símbolos.
#   missing_epoch    sin SOURCE_DATE_EPOCH, la configuración falla.

file(REMOVE_RECURSE ${WORK_DIR})

set(source_dir ${WORK_DIR}/src)
set(build_dir ${WORK_DIR}/build)

file(WRITE ${source_dir}/CMakeLists.txt "\
cmake_minimum_required(VERSION 3.29)
project(distribution_case CXX)
list(APPEND CMAKE_MODULE_PATH \${MZ_CMAKE_DIR})
include(mz_distribution)
add_executable(sample main.cpp)
mz_distribute(sample)
")
file(WRITE ${source_dir}/main.cpp "\
int a_visible_symbol() { return 0; }
int main() { return a_visible_symbol(); }
")

set(distribution ON)
if(MODE STREQUAL "off")
    set(distribution OFF)
endif()
set(ENV{SOURCE_DATE_EPOCH} 1700000000)
if(MODE STREQUAL "missing_epoch")
    unset(ENV{SOURCE_DATE_EPOCH})
endif()

execute_process(
    COMMAND ${CMAKE_COMMAND}
        -S ${source_dir}
        -B ${build_dir}
        -G ${GENERATOR}
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_CXX_COMPILER=${CXX_COMPILER}
        -DCMAKE_CXX_FLAGS=-g
        -DCMAKE_BUILD_TYPE=Release
        -DMZ_CMAKE_DIR=${MZ_CMAKE_DIR}
        -DMZ_DISTRIBUTION=${distribution}
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
)
if(MODE STREQUAL "missing_epoch")
    if(result EQUAL 0)
        message(FATAL_ERROR "La configuración pasó sin la fecha del commit.")
    endif()
    message("${output}")
    return()
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "La configuración falló:\n${output}")
endif()

execute_process(
    COMMAND ${CMAKE_COMMAND} --build ${build_dir}
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "La compilación falló:\n${output}")
endif()

# El nombre de la función está en la tabla de símbolos o no está en ningún lado.
function(expect_symbol file expected)
    file(STRINGS ${file} found REGEX "a_visible_symbol")
    if(expected AND NOT found)
        message(FATAL_ERROR "${file} perdió sus símbolos.")
    elseif(NOT expected AND found)
        message(FATAL_ERROR "${file} todavía tiene símbolos: ${found}")
    endif()
endfunction()

if(MODE STREQUAL "off")
    expect_symbol(${build_dir}/sample TRUE)
    if(EXISTS ${build_dir}/sample.debug)
        message(FATAL_ERROR "Apareció un .debug sin MZ_DISTRIBUTION.")
    endif()
    return()
endif()

expect_symbol(${build_dir}/sample FALSE)
expect_symbol(${build_dir}/sample.debug TRUE)
# El ejecutable dice cómo se llama el archivo de sus símbolos: así lo encuentra gdb.
file(STRINGS ${build_dir}/sample link REGEX "sample\\.debug")
if(NOT link)
    message(FATAL_ERROR "El ejecutable no nombra a sample.debug.")
endif()
execute_process(COMMAND ${build_dir}/sample RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "El ejecutable sin símbolos no corre: ${result}")
endif()
