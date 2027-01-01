# El ejecutable que se publica: sin símbolos, y con los mismos bytes cada vez que se compila
# el mismo commit.
#
#   mz_distribute(<target>)
#
# Con MZ_DISTRIBUTION (los presets de release de la CD), después de enlazar el ejecutable lo
# separa en dos:
#
#   game         lo que se publica
#   game.debug   sus símbolos, que se guardan aparte
#
# Con el .debug al lado, gdb lo encuentra solo: el ejecutable guarda su nombre y un CRC de su
# contenido. Así se puede leer un crash de un jugador sin publicar los símbolos.
#
# Lo que hace que los bytes se repitan, y qué arregla cada cosa:
#
#   SOURCE_DATE_EPOCH    la hora: las herramientas la usan en vez del reloj. Va en el ambiente y
#                        no como opción de CMake, porque la leen el compilador y el enlazador, y
#                        CMake no les puede pasar variables. Aquí solo se exige.
#   -ffile-prefix-map    la ruta: la carpeta del repo queda como "." en los símbolos y en los
#                        mensajes de los asserts. Va en las banderas del preset para que alcance
#                        también a las dependencias que se compilan con el proyecto.
#   la imagen fijada     el compilador: otra versión genera otro código (tools/cd/images).
#
# Lo comprueba tools/cd/reproducible.sh.

include_guard(GLOBAL)

option(MZ_DISTRIBUTION "Separar los símbolos del ejecutable y exigir SOURCE_DATE_EPOCH" OFF)

if(MZ_DISTRIBUTION)
    if(NOT "$ENV{SOURCE_DATE_EPOCH}" MATCHES "^[0-9]+$")
        message(FATAL_ERROR
            "MZ_DISTRIBUTION necesita SOURCE_DATE_EPOCH, los segundos desde 1970 de la fecha "
            "del commit, y vale '$ENV{SOURCE_DATE_EPOCH}'.\n"
            "tools/cd/build.sh la define. A mano: "
            "SOURCE_DATE_EPOCH=$(git log -1 --format=%ct)")
    endif()
    if(NOT CMAKE_OBJCOPY OR NOT CMAKE_STRIP)
        message(FATAL_ERROR "MZ_DISTRIBUTION necesita objcopy y strip, de binutils o de LLVM.")
    endif()
endif()

function(mz_distribute target)
    if(NOT MZ_DISTRIBUTION)
        return()
    endif()
    # El orden importa: los símbolos se copian antes de quitarlos, y el enlace va al final,
    # porque guarda un CRC del .debug terminado. El nombre va sin carpeta: se corre desde la del
    # ejecutable.
    set(symbols $<TARGET_FILE_NAME:${target}>.debug)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} --only-keep-debug $<TARGET_FILE_NAME:${target}> ${symbols}
        COMMAND ${CMAKE_STRIP} $<TARGET_FILE_NAME:${target}>
        COMMAND ${CMAKE_OBJCOPY} --add-gnu-debuglink=${symbols} $<TARGET_FILE_NAME:${target}>
        WORKING_DIRECTORY $<TARGET_FILE_DIR:${target}>
        COMMENT "Separando los símbolos de ${target}"
        VERBATIM
    )
endfunction()
