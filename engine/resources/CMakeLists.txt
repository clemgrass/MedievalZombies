mz_add_module(engine_resources LAYER system
    SOURCES
        src/loader.cpp
    PUBLIC_DEPS engine_core engine_platform
)

# La carpeta de lo cocinado del build, para cargar los archivos sueltos en desarrollo sin
# pasarle una ruta al juego. En Release no se define: el juego lee del paquete, y un ejecutable
# que se distribuye no lleva una ruta de la máquina donde se compiló.
target_compile_definitions(engine_resources PUBLIC
    $<$<NOT:$<CONFIG:Release>>:MZ_COOKED_FOLDER="${PROJECT_BINARY_DIR}/assets">)
