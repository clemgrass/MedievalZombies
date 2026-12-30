# Una herramienta de desarrollo (mz/core/cvar.h): cada preset dice si va. Sin ella, como en
# release, cada CVar es una constante.
option(MZ_CVARS "Registrar las CVars y poder cambiarlas con --cvar" OFF)

mz_add_module(engine_core LAYER core
    SOURCES
        src/asset_format.cpp
        src/assert.cpp
        src/core.cpp
        $<$<BOOL:${MZ_CVARS}>:src/cvar.cpp>
        src/fixed_timestep.cpp
        src/mat.cpp
        src/mesh_view.cpp
        src/offset_allocator.cpp
        src/package_format.cpp
        src/projection.cpp
        src/quat.cpp
        src/region.cpp
        src/transform.cpp
        $<$<BOOL:${MZ_FUNCTION_TRACE}>:src/zone_trace.cpp>
    # PUBLIC: MZ_ZONE se expande en quien la usa, que necesita el header de Tracy.
    PUBLIC_DEPS $<$<BOOL:${MZ_TRACY}>:Tracy::TracyClient>
    PRIVATE_DEPS engine_platform
)

# PUBLIC por lo mismo: las macros valen igual en todo el engine y en el juego.
target_compile_definitions(engine_core PUBLIC
    MZ_CVARS=$<BOOL:${MZ_CVARS}>
    MZ_FUNCTION_TRACE=$<BOOL:${MZ_FUNCTION_TRACE}>
    MZ_TRACY=$<BOOL:${MZ_TRACY}>)
