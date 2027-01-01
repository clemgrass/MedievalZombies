# Un programa mínimo para probar el toolchain file de Windows. Es un proyecto aparte, que no
# entra al build del juego: lo compila tools/cd/check-windows.sh.
cmake_minimum_required(VERSION 3.29)
project(windows_minimal CXX)

add_executable(windows_minimal main.cpp)
target_compile_features(windows_minimal PRIVATE cxx_std_20)
