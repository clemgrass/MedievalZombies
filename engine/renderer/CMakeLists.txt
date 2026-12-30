mz_add_module(engine_renderer LAYER system
    SOURCES
        src/barrier.cpp
        src/frame_target.cpp
        src/placement.cpp
        src/test_pattern.cpp
        src/window_blit.cpp
    PUBLIC_DEPS engine_gpu
)
