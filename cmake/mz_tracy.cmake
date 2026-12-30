# Las dos herramientas que alimentan las macros de mz/core/zone.h. Cada preset prende la suya
# en CMakePresets.json:
#
#   MZ_FUNCTION_TRACE   la traza de funciones: debug, debug-gcc y coverage
#   MZ_TRACY            el profiler: relwithdebinfo
#
# En release no hay ninguna, y Tracy ni siquiera se baja.
#
# Con MZ_TRACY, este archivo baja el cliente de Tracy, la parte que va dentro del juego, y deja
# el target Tracy::TracyClient, que solo enlaza engine_core. El servidor, el programa que
# muestra las zonas, tiene que ser de la misma versión: docs/process/profiling.md dice cómo
# conseguirlo. Al cambiar la versión de abajo, cambia también esa guía.

include_guard(GLOBAL)

option(MZ_FUNCTION_TRACE "Anotar en una traza las funciones con MZ_ZONE y MZ_TRACE_ONLY" OFF)
option(MZ_TRACY "Compilar el cliente de Tracy, y las MZ_ZONE como zonas suyas" OFF)

if(MZ_TRACY AND MZ_FUNCTION_TRACE)
    message(FATAL_ERROR "MZ_TRACY y MZ_FUNCTION_TRACE no van juntos: MZ_ZONE alimenta a uno solo.")
endif()

if(MZ_TRACY)
    include(FetchContent)

    set(MZ_TRACY_VERSION 0.15.1)

    # block() deja las opciones de Tracy dentro de este bloque: no llegan al resto del build.
    block()
        set(TRACY_STATIC ON)
        set(TRACY_ENABLE ON)
        # Graba solo mientras hay un servidor conectado. Sin esto, Tracy guarda en memoria todas
        # las zonas desde que arranca el juego, sin tope, por si alguien se conecta después.
        set(TRACY_ON_DEMAND ON)
        # Por defecto, el juego aceptaría conexiones desde cualquier máquina de la red.
        set(TRACY_ONLY_LOCALHOST ON)
        # Tracy captura SIGABRT, SIGSEGV y otras señales para avisarle al servidor. Un assert que
        # falla tiene que abortar y dejar su core dump sin pasar por ahí.
        set(TRACY_NO_CRASH_HANDLER ON)

        FetchContent_Declare(Tracy
            URL https://github.com/wolfpld/tracy/archive/refs/tags/v${MZ_TRACY_VERSION}.tar.gz
            URL_HASH SHA256=a76f40ad734dcbf1f0fcb9b010b20be7aa61799ccd1f0cfd9204d741055625a4
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            # Sus headers entran como headers del sistema: nuestros warnings no los revisan.
            SYSTEM
        )
        FetchContent_MakeAvailable(Tracy)
    endblock()
endif()
