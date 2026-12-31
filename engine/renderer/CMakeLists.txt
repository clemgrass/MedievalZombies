mz_add_module(engine_renderer LAYER system
    SOURCES
        src/barrier.cpp
        src/frame_target.cpp
        src/mesh_pass.cpp
        src/piece_mesh.cpp
        src/pipeline.cpp
        src/placement.cpp
        src/static_mesh.cpp
        src/test_pattern.cpp
        src/window_blit.cpp
    PUBLIC_DEPS engine_core engine_gpu
)
