mz_add_module(engine_slicing LAYER system
    SOURCES
        src/classify.cpp
        src/section.cpp
        src/split.cpp
    PUBLIC_DEPS engine_core
)
