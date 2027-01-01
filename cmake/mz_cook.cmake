# El cocinado de assets en el build: cada .blend se exporta a .glb con el Blender fijado
# (cmake/mz_blender.cmake), y el .glb se cocina al binario que carga el juego con mz_cook
# (tools/cooker/).
#
#   mz_cook_blend(<target> <archivo.blend>...)
#
#   modelos/cubo.blend ──blender -b──▶ <build>/modelos/cubo.glb ──mz_cook──▶ <build>/modelos/cubo.mzasset
#
# Las rutas son relativas a la carpeta actual, y las salidas quedan en la misma ruta dentro
# del build. El target, que compila con ALL, agrupa los assets cocinados.
#
# Ninja rehace solo lo que cambió: tocar un .blend lo reexporta y lo recocina; cambiar el
# cocinador recocina todos los assets (puede cambiar lo que escribe), sin reexportar. Si el
# cocinador falla, el build falla con su mensaje, y la salida queda como estaba: mz_cook
# escribe a un temporal y lo renombra.
#
# El cocinador es el target mz_cook, que tiene que existir antes de llamar a la función. Un
# proyecto sin ese target (los proyectos de prueba de tests/tools/) da en
# MZ_COOK_EXECUTABLE la ruta de un mz_cook ya compilado.
#
# Con MZ_COOKED_DIR (cmake/mz_cooked.cmake) nada de esto corre: los dos archivos de cada .blend
# se copian de otro build, sin Blender ni cocinador.

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/mz_cooked.cmake)
if(NOT MZ_COOKED_DIR)
    include(${CMAKE_CURRENT_LIST_DIR}/mz_blender.cmake)
endif()

function(mz_cook_blend target)
    if(MZ_COOKED_DIR)
        set(files)
        foreach(blend IN LISTS ARGN)
            foreach(extension IN ITEMS .glb .mzasset)
                cmake_path(REPLACE_EXTENSION blend LAST_ONLY ${extension} OUTPUT_VARIABLE file)
                list(APPEND files ${file})
            endforeach()
        endforeach()
        _mz_copy_cooked(${target} ${files})
        return()
    endif()

    # Con el nombre del target en DEPENDS, CMake lo compila antes, y recocina cuando cambia. En
    # COMMAND va su ruta: el nombre solo sirve como primera palabra, y con cobertura no lo es.
    if(TARGET mz_cook)
        set(cooker mz_cook)
        set(cooker_path $<TARGET_FILE:mz_cook>)
    elseif(MZ_COOK_EXECUTABLE)
        set(cooker ${MZ_COOK_EXECUTABLE})
        set(cooker_path ${MZ_COOK_EXECUTABLE})
    else()
        message(FATAL_ERROR "mz_cook_blend(${target}): no hay cocinador. Declara el target "
            "mz_cook antes, o da la ruta de uno compilado en MZ_COOK_EXECUTABLE.")
    endif()

    set(outputs)
    foreach(blend IN LISTS ARGN)
        _mz_export_blend(${blend} glb)
        cmake_path(REPLACE_EXTENSION glb LAST_ONLY .mzasset OUTPUT_VARIABLE asset)
        cmake_path(REPLACE_EXTENSION blend LAST_ONLY .mzasset OUTPUT_VARIABLE relative)
        # Con cobertura, mz_cook guarda sus contadores en un archivo mapeado en memoria. Sin un
        # nombre propio, los cocinados que corren a la vez comparten default.profraw, y si uno lo
        # recorta mientras otro lo usa, el segundo muere con SIGBUS (#210). El reporte no lee
        # estos archivos.
        set(environment)
        if(MZ_COVERAGE)
            set(environment ${CMAKE_COMMAND} -E env LLVM_PROFILE_FILE=${asset}.profraw)
        endif()
        add_custom_command(
            OUTPUT ${asset}
            COMMAND ${environment} ${cooker_path} ${glb} ${asset}
            DEPENDS ${glb} ${cooker}
            COMMENT "Cocinando ${relative}"
            VERBATIM
        )
        list(APPEND outputs ${asset})
    endforeach()
    add_custom_target(${target} ALL DEPENDS ${outputs})
endfunction()
