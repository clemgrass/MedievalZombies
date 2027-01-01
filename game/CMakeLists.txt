# Una herramienta de desarrollo (src/input_trace.h): cada preset dice si va, y release no la
# lleva.
option(MZ_INPUT_TRACE "Compilar la traza del input, que se pide con MZ_INPUT_TRACE=1" OFF)

mz_add_module(game LAYER game EXECUTABLE
    SOURCES
        $<$<BOOL:${MZ_CVARS}>:src/cvar_arguments.cpp>
        $<$<BOOL:${MZ_INPUT_TRACE}>:src/input_trace.cpp>
        src/drawing.cpp
        src/gpu_pieces.cpp
        src/main.cpp
        src/models.cpp
    PRIVATE_DEPS game_simulation engine_platform engine_core engine_gpu engine_input
                 engine_renderer engine_resources engine_slicing
)
target_compile_definitions(game PRIVATE MZ_INPUT_TRACE=$<BOOL:${MZ_INPUT_TRACE}>)
# Los modelos que lee al arrancar: compilar solo el juego también los cocina.
add_dependencies(game assets)
# En Release van adentro, en un paquete, y el juego es un solo archivo. En los demás presets los
# lee sueltos de la carpeta del build: cambiar un modelo no vuelve a enlazar el juego.
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    mz_embed_package(game ${PROJECT_BINARY_DIR}/assets/game.mzpak)
    # En Windows, un programa dice al compilarse si usa la consola. Si la usara, al abrir el juego
    # con doble clic quedaría una ventana de texto detrás. En debug sí la usa: ahí se lee stderr.
    # En Linux, CMake ignora la propiedad.
    set_target_properties(game PROPERTIES WIN32_EXECUTABLE ON)
endif()
mz_embed_shaders(game HEADER embedded_shaders.h NAMESPACE mz::game
    mesh.frag
    mesh.vert
)
mz_distribute(game)
