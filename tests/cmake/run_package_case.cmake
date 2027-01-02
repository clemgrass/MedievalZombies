# Prueba el paquete (cmake/mz_package.cmake, cmake/mz_package_elf.S.in y mz_pack) con un proyecto
# mínimo: un recurso de mentira, el paquete que lo lleva, un programa con el paquete adentro y
# otro, de la misma carpeta, con otro archivo.
#
# Se llama con `cmake -DMZ_CMAKE_DIR=<cmake/> -DPACK=<mz_pack> -DWORK_DIR=<carpeta>
# -DGENERATOR=<generador> -DMAKE_PROGRAM=<ninja> -DC_COMPILER=<compilador de C>
# -DOBJCOPY=<objcopy> -DMODE=<caso> -P run_package_case.cmake`. PACK es el que compiló este build.
# Los casos:
#
#   embeds            la sección .mzpak de cada programa tiene los mismos bytes que su archivo;
#                     compilar otra vez no hace nada; cambiar el recurso rearma el paquete y vuelve
#                     a enlazar.
#   missing_tool      sin mz_pack, la configuración falla y dice qué falta.
#   missing_resource  mz_pack con un recurso que no existe falla, y no deja el paquete.
#   usage             mz_pack sin recursos falla, y dice cómo se usa.
#
# Los casos que deben fallar muestran la salida, y su test la reconoce con
# PASS_REGULAR_EXPRESSION.

file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})

if(MODE MATCHES "^(missing_resource|usage)$")
    set(package ${WORK_DIR}/game.mzpak)
    set(arguments ${package} ${WORK_DIR})
    if(MODE STREQUAL "missing_resource")
        list(APPEND arguments models/no_existe.mzasset)
    endif()
    execute_process(COMMAND ${PACK} ${arguments} ERROR_VARIABLE output RESULT_VARIABLE result)
    if(result EQUAL 0 OR EXISTS ${package})
        message(FATAL_ERROR "mz_pack tenía que fallar sin dejar nada: ${result}")
    endif()
    message("${output}")
    return()
endif()

set(source_dir ${WORK_DIR}/src)
set(build_dir ${WORK_DIR}/build)
set(resource ${build_dir}/models/room.mzasset)
set(package ${build_dir}/game.mzpak)

file(WRITE ${source_dir}/CMakeLists.txt "\
cmake_minimum_required(VERSION 3.29)
project(package_case C ASM)
list(APPEND CMAKE_MODULE_PATH \${MZ_CMAKE_DIR})
include(mz_package)
if(PACK)
    add_executable(mz_pack IMPORTED)
    set_target_properties(mz_pack PROPERTIES IMPORTED_LOCATION \${PACK})
endif()
mz_package(game_package game.mzpak models/room.mzasset)
add_executable(sample main.c)
mz_embed_package(sample \${CMAKE_CURRENT_BINARY_DIR}/game.mzpak)
add_executable(neighbor main.c)
mz_embed_package(neighbor \${CMAKE_CURRENT_SOURCE_DIR}/neighbor.txt)
")
file(WRITE ${source_dir}/main.c "int main(void) { return 0; }\n")
file(WRITE ${source_dir}/neighbor.txt "el del vecino")
file(WRITE ${resource} "uno")

if(MODE STREQUAL "missing_tool")
    set(PACK "")
endif()
execute_process(
    COMMAND ${CMAKE_COMMAND}
        -S ${source_dir}
        -B ${build_dir}
        -G ${GENERATOR}
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
        -DCMAKE_BUILD_TYPE=Release
        -DMZ_CMAKE_DIR=${MZ_CMAKE_DIR}
        -DPACK=${PACK}
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
)
if(MODE STREQUAL "missing_tool")
    if(result EQUAL 0)
        message(FATAL_ERROR "La configuración pasó sin mz_pack.")
    endif()
    message("${output}")
    return()
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "La configuración falló:\n${output}")
endif()

# Compila y deja la salida en `output`.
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
    set(output "${output}" PARENT_SCOPE)
endfunction()

# La sección de `program` es `file`, byte a byte, y lleva `content`.
function(expect_embedded program file content)
    set(section ${WORK_DIR}/${program}.bin)
    execute_process(
        COMMAND ${OBJCOPY} -O binary --only-section=.mzpak ${build_dir}/${program} ${section}
        COMMAND_ERROR_IS_FATAL ANY
    )
    file(SHA256 ${section} embedded)
    file(SHA256 ${file} expected)
    if(NOT embedded STREQUAL expected)
        message(FATAL_ERROR "La sección .mzpak de ${program} no tiene los bytes de ${file}.")
    endif()
    file(STRINGS ${section} found REGEX "${content}")
    if(NOT found)
        message(FATAL_ERROR "La sección de ${program} no lleva '${content}'.")
    endif()
endfunction()

build()
expect_embedded(sample ${package} "uno")
expect_embedded(neighbor ${source_dir}/neighbor.txt "el del vecino")
build()
if(NOT output MATCHES "no work to do")
    message(FATAL_ERROR "Sin cambiar nada, el build volvió a trabajar:\n${output}")
endif()

file(WRITE ${resource} "otro contenido")
build()
expect_embedded(sample ${package} "otro contenido")
