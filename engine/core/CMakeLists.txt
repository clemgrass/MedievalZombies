mz_add_module(engine_core LAYER core
    SOURCES
        src/asset_format.cpp
        src/assert.cpp
        src/core.cpp
        src/mat.cpp
        src/mesh_view.cpp
        src/offset_allocator.cpp
        src/package_format.cpp
        src/projection.cpp
        src/quat.cpp
        src/region.cpp
    PRIVATE_DEPS engine_platform
)
