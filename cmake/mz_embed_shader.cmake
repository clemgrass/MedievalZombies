# Escribe un .cpp con un shader compilado adentro. Lo corre el build, para mz_embed_shaders
# (cmake/mz_shaders.cmake):
#
#   cmake -DINPUT=<archivo.spv> -DOUTPUT=<archivo.cpp> -DHEADER=<header que la declara>
#         -DFUNCTION=<función> -P mz_embed_shader.cmake
#
# SPIR-V son palabras de 32 bits, y Vulkan las pide así, alineadas. El archivo las guarda en
# little-endian: los cuatro bytes de cada una se dan vuelta.

file(READ ${INPUT} words HEX)
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1U," words "${words}")
# Ocho por línea.
string(REPEAT "0x........U," 8 line)
string(REGEX REPLACE "(${line})" "\\1\n    " words "${words}")

string(CONFIGURE [[
// Generado por cmake/mz_embed_shader.cmake. No se edita a mano.
#include "@HEADER@"

#include <cstdint>
#include <span>

namespace {
constexpr std::uint32_t words[] = {
    @words@
};
} // namespace

std::span<const std::uint32_t> @FUNCTION@() { return words; }
]] code @ONLY)
# WRITE y no CONFIGURE, que deja el archivo como está si no cambió: con la fecha vieja, Ninja lo
# rehacería en cada build.
file(WRITE ${OUTPUT} "${code}")
