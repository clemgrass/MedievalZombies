# Los shaders en el build: cada archivo GLSL se compila a SPIR-V, el binario que recibe
# Vulkan, con glslc. En Debug, además, spirv-val revisa que cumpla las reglas de SPIR-V.
#
#   mz_compile_shaders(<target> <archivo.vert|.frag|.comp>...)
#
#   sky.frag ──glslc──▶ <build>/sky.frag.spv.tmp ──spirv-val──▶ <build>/sky.frag.spv
#
# Las rutas son relativas a la carpeta actual, y las salidas quedan en la misma ruta dentro
# del build. La extensión del fuente se conserva, porque dice la etapa: sky.vert y sky.frag
# son dos shaders. El target, que compila con ALL, agrupa los .spv.
#
# Ninja recompila solo lo que cambió. Mientras compila, glslc anota en un archivo de
# dependencias (.spv.d) cada archivo que leyó con #include, y Ninja lo lee: cambiar uno
# recompila los shaders que lo incluyen, y ninguno más.
#
# El .spv aparece con su nombre recién al final, con un rename. Si algo falla, el build falla
# con el mensaje de la herramienta y el .spv anterior queda como estaba.
#
# Las banderas, según la configuración, como en el C++:
#
#   Debug           -O0 -g   RenderDoc muestra el GLSL, con sus nombres
#   RelWithDebInfo  -O -g    lo mismo sobre el shader optimizado, el que se mide
#   Release         -O       sin -g, que guarda en el .spv la ruta del fuente: dos carpetas
#                            distintas darían bytes distintos
#
# Un warning de glslc es un error en todas, también con --compile-no-warning-as-error, que es
# solo para el C++.
#
# Con MZ_COOKED_DIR (cmake/mz_cooked.cmake) los .spv se copian de otro build, y no hace falta
# ninguna de las dos herramientas.

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/mz_cooked.cmake)

if(NOT MZ_COOKED_DIR)
    find_program(MZ_GLSLC glslc DOC "El compilador de GLSL a SPIR-V")
    if(NOT MZ_GLSLC)
        message(FATAL_ERROR "No se encontró glslc (en Arch, el paquete shaderc).\n"
            "El build lo necesita para compilar los shaders.")
    endif()

    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        find_program(MZ_SPIRV_VAL spirv-val DOC "El validador de SPIR-V, solo en Debug")
        if(NOT MZ_SPIRV_VAL)
            message(FATAL_ERROR "No se encontró spirv-val (en Arch, el paquete spirv-tools).\n"
                "El build de Debug lo necesita para validar los shaders.")
        endif()
    endif()
endif()

function(mz_compile_shaders target)
    if(MZ_COOKED_DIR)
        list(TRANSFORM ARGN APPEND .spv OUTPUT_VARIABLE files)
        _mz_copy_cooked(${target} ${files})
        return()
    endif()

    # El destino va siempre: por defecto, glslc escribe SPIR-V 1.0, el de Vulkan 1.0.
    set(environment vulkan1.3)

    set(validate)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(flags -O0 -g)
    elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
        set(flags -O -g)
    else()
        set(flags -O)
    endif()

    set(outputs)
    foreach(shader IN LISTS ARGN)
        cmake_path(ABSOLUTE_PATH shader BASE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            NORMALIZE OUTPUT_VARIABLE source)
        set(output ${CMAKE_CURRENT_BINARY_DIR}/${shader}.spv)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            set(validate COMMAND ${MZ_SPIRV_VAL} --target-env ${environment} ${output}.tmp)
        endif()
        # -MT: el archivo de dependencias nombra el .spv, no el temporal que escribe glslc.
        add_custom_command(
            OUTPUT ${output}
            COMMAND ${MZ_GLSLC} --target-env=${environment} -Werror ${flags}
                -MD -MF ${output}.d -MT ${output} -o ${output}.tmp ${source}
            ${validate}
            COMMAND ${CMAKE_COMMAND} -E rename ${output}.tmp ${output}
            DEPENDS ${source}
            DEPFILE ${output}.d
            COMMENT "Compilando ${shader}"
            VERBATIM
        )
        list(APPEND outputs ${output})
    endforeach()
    add_custom_target(${target} ALL DEPENDS ${outputs})
endfunction()

# Mete shaders ya compilados dentro de un ejecutable, para que el juego los tenga sin leer
# archivos:
#
#   mz_embed_shaders(<target> HEADER <header> NAMESPACE <namespace> <shader>...)
#
#   shaders/sky.frag → <build>/shaders/sky.frag.spv → <namespace>::sky_frag()
#
# El header lo escribe quien los usa, con una función por shader que devuelve sus palabras:
# std::span<const std::uint32_t> sky_frag(). Lo generado es solo el .cpp: así clang-tidy, que
# corre sin compilar, no busca un header que todavía no existe.
#
# Los shaders son los de shaders/, por su nombre ahí, y los compila el target `shaders`.
# TODO(#195): el juego los va a leer con el cargador, y esto se borra.
function(mz_embed_shaders target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "HEADER;NAMESPACE" "")
    set(script ${PROJECT_SOURCE_DIR}/cmake/mz_embed_shader.cmake)
    foreach(shader IN LISTS arg_UNPARSED_ARGUMENTS)
        set(input ${PROJECT_BINARY_DIR}/shaders/${shader}.spv)
        set(output ${CMAKE_CURRENT_BINARY_DIR}/${shader}.cpp)
        string(MAKE_C_IDENTIFIER ${shader} function)
        add_custom_command(
            OUTPUT ${output}
            COMMAND ${CMAKE_COMMAND} -DINPUT=${input} -DOUTPUT=${output} -DHEADER=${arg_HEADER}
                -DFUNCTION=${arg_NAMESPACE}::${function} -P ${script}
            DEPENDS ${input} ${script}
            COMMENT "Incrustando ${shader}"
            VERBATIM
        )
        target_sources(${target} PRIVATE ${output})
    endforeach()
    add_dependencies(${target} shaders)
endfunction()
