# Compilar para Windows x86-64 desde Linux, con llvm-mingw: Clang, lld, libc++ y el UCRT.
#
# Un toolchain file le dice a CMake que el programa no es para la máquina que compila: para qué
# sistema es, con qué compilador se hace y dónde buscar sus bibliotecas. CMake lo lee antes que
# nada, y por eso se elige al configurar (toolchainFile en los presets cd-windows y
# cd-windows-debug).
#
# Vale dentro de la imagen de tools/cd/images, que trae el compilador en el PATH.

# Con otro sistema que el que compila, CMake entiende que es una compilación cruzada.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

# libc++ y libunwind van dentro del .exe: queda dependiendo solo de las DLL de Windows.
set(CMAKE_EXE_LINKER_FLAGS_INIT -static)

# Las bibliotecas y los headers son los de Windows; los programas que corren durante el build, los
# de Linux.
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Con qué se corre un .exe en Linux: lo usan CTest y `cmake --build --target test`.
set(CMAKE_CROSSCOMPILING_EMULATOR wine)
