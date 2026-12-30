mz_add_module(engine_input LAYER system
    SOURCES
        src/action_map.cpp
        src/analog.cpp
        src/controls.cpp
        src/pending_input.cpp
        src/triggers.cpp
    PUBLIC_DEPS engine_core engine_platform
)
