# El paquete: un solo archivo con todos los recursos cocinados, y cómo entra en un ejecutable.
#
#   mz_package(<target> <paquete.mzpak> <recurso>...)
#   mz_embed_package(<target> <archivo>)
#
#   models/room.mzasset ─┐
#   models/…            ─┴─mz_pack─▶ game.mzpak ──.incbin──▶ la sección .mzpak del ejecutable
#
# mz_package arma el paquete con mz_pack (tools/cooker/). Las rutas son relativas a la carpeta
# actual del build, y la de cada recurso es también su nombre adentro del paquete. El target, que
# compila con ALL, lo rehace cuando cambia un recurso o la herramienta.
#
# Con MZ_COOKED_DIR (cmake/mz_cooked.cmake), el paquete se copia de otro build, como todo lo
# cocinado: así los ejecutables de Linux y de Windows llevan los mismos bytes.
#
# mz_embed_package mete un archivo en un ejecutable y lo vuelve a enlazar cuando cambia. Da lo
# mismo qué archivo sea. Si es de otra carpeta del build, el ejecutable tiene que depender además
# del target que lo hace.

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/mz_cooked.cmake)

function(mz_package target package)
    if(MZ_COOKED_DIR)
        _mz_copy_cooked(${target} ${package})
        return()
    endif()
    if(NOT TARGET mz_pack)
        message(FATAL_ERROR "mz_package(${target}): falta el target mz_pack (tools/cooker/), que "
            "se declara antes.")
    endif()

    set(output ${CMAKE_CURRENT_BINARY_DIR}/${package})
    list(TRANSFORM ARGN PREPEND ${CMAKE_CURRENT_BINARY_DIR}/ OUTPUT_VARIABLE resources)
    # Con cobertura, un nombre propio para sus contadores, como en mz_cook_blend.
    set(environment)
    if(MZ_COVERAGE)
        set(environment ${CMAKE_COMMAND} -E env LLVM_PROFILE_FILE=${output}.profraw)
    endif()
    add_custom_command(
        OUTPUT ${output}
        COMMAND ${environment} $<TARGET_FILE:mz_pack> ${output} ${CMAKE_CURRENT_BINARY_DIR} ${ARGN}
        DEPENDS ${resources} mz_pack
        COMMENT "Armando ${package}"
        VERBATIM
    )
    add_custom_target(${target} ALL DEPENDS ${output})
endfunction()

function(mz_embed_package target file)
    # Uno por target: las propiedades de un archivo valen para toda la carpeta, así que dos
    # ejecutables con el mismo .S llevarían los dos el último paquete.
    set(source ${CMAKE_CURRENT_BINARY_DIR}/${target}_package.S)
    # Cada formato de ejecutable declara sus secciones con otra sintaxis.
    set(format elf)
    if(WIN32)
        set(format pe)
    endif()
    configure_file(
        ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/mz_package_${format}.S.in ${source} @ONLY)
    target_sources(${target} PRIVATE ${source})
    # El ensamblador lee el archivo con .incbin, y CMake no lo ve: la dependencia se la dice esto.
    set_source_files_properties(${source} PROPERTIES OBJECT_DEPENDS ${file})
endfunction()
