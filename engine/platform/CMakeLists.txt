# Lo que SDL no da, en la versión de cada sistema. El código no pregunta en cuál está: lo decide
# qué archivos se compilan.
if(WIN32)
    set(system_sources
        src/embedded_package_windows.cpp
        src/file_windows.cpp
        src/memory_windows.cpp
    )
else()
    set(system_sources
        src/embedded_package_linux.cpp
        src/file_linux.cpp
        src/memory_linux.cpp
    )
endif()

mz_add_module(engine_platform LAYER platform
    SOURCES
        ${system_sources}
        src/context_sdl.cpp
        src/key_sdl.cpp
        src/message_box_sdl.cpp
        # En los dos, aunque solo Windows la use: así la prueban los tests de cada PR.
        src/pe_package.cpp
        src/vulkan_sdl.cpp
        src/window_sdl.cpp
    # PUBLIC: los headers de platform nombran tipos de Vulkan (VkInstance, VkSurfaceKHR).
    PUBLIC_DEPS mz_vulkan_headers
    # PRIVATE: SDL no sale de platform, y quien enlaza con platform no hereda sus headers.
    # Con el paquete del sistema igual se ven (están en /usr/include): la regla la hace
    # cumplir tools/ci/cpp-subset.sh.
    PRIVATE_DEPS SDL3::SDL3
)
