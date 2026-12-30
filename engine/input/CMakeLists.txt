mz_add_module(engine_input LAYER system
    SOURCES
        src/analog.cpp
        src/pending_input.cpp
    PUBLIC_DEPS engine_core engine_platform
)
