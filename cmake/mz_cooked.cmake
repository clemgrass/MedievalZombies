# Lo que ya cocinó otro build: los modelos (.glb y .mzasset), su paquete (.mzpak) y los shaders
# (.spv).
#
# Con MZ_COOKED_DIR, mz_cook_blend (cmake/mz_cook.cmake), mz_package (cmake/mz_package.cmake) y
# mz_compile_shaders (cmake/mz_shaders.cmake) copian esos archivos en vez de hacerlos, y el build
# no necesita Blender ni glslc. La carpeta tiene las mismas rutas que un build, así que sirve la de
# cualquier build del mismo commit:
#
#   <MZ_COOKED_DIR>/assets/models/room.mzasset ──▶ <build>/assets/models/room.mzasset
#
# La usan los presets de la CD: los assets se cocinan una sola vez, en el contenedor de la CI, y
# las imágenes que compilan el juego no tienen esas herramientas.
#
# Nadie revisa que los archivos sean del mismo commit: lo cuida quien llena la carpeta.

include_guard(GLOBAL)

set(MZ_COOKED_DIR "" CACHE PATH
    "Una carpeta con los modelos y los shaders ya cocinados. Vacía: los cocina este build")

#   _mz_copy_cooked(<target> <archivo>...)
#
# Copia los archivos, con su ruta relativa a la carpeta actual del build. Si falta uno, falla la
# configuración: es mejor que enterarse a mitad de la compilación.
function(_mz_copy_cooked target)
    cmake_path(RELATIVE_PATH CMAKE_CURRENT_BINARY_DIR BASE_DIRECTORY ${PROJECT_BINARY_DIR}
        OUTPUT_VARIABLE relative_dir)
    set(outputs)
    foreach(file IN LISTS ARGN)
        set(input ${MZ_COOKED_DIR}/${relative_dir}/${file})
        set(output ${CMAKE_CURRENT_BINARY_DIR}/${file})
        if(NOT EXISTS ${input})
            message(FATAL_ERROR "Falta ${input}\n"
                "MZ_COOKED_DIR tiene que ser un build que ya cocinó los modelos y los shaders.")
        endif()
        add_custom_command(
            OUTPUT ${output}
            COMMAND ${CMAKE_COMMAND} -E copy ${input} ${output}
            DEPENDS ${input}
            COMMENT "Copiando ${file}, ya cocinado"
            VERBATIM
        )
        list(APPEND outputs ${output})
    endforeach()
    add_custom_target(${target} ALL DEPENDS ${outputs})
endfunction()
