mz_add_module(engine_slicing LAYER system
    SOURCES
        src/cap.cpp
        src/classify.cpp
        src/contours.cpp
        src/pieces.cpp
        src/section.cpp
        src/split.cpp
        src/triangulate.cpp
    PUBLIC_DEPS engine_core
)
