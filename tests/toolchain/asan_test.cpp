// ASan detecta y aborta. Solo se compila con MZ_SANITIZE y MZ_SANITIZE_ADDRESS: sin ASan, esta
// lectura es comportamiento indefinido silencioso y el test fallaría. La suite termina en
// AsanDeathTest, y por eso lleva las etiquetas `sanitizer` y `asan`.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

namespace {

// La lectura va por un puntero crudo: sin optimizar, libstdc++ (desde GCC 15) revisa el
// rango de std::array::operator[] con _GLIBCXX_ASSERTIONS y aborta antes de que ASan vea
// el acceso. Por el puntero no hay revisión de la biblioteca, que es lo que ASan cubre.
int read_at(std::size_t index) {
    const std::array<int, 4> values = {1, 2, 3, 4};
    const int *data = values.data();
    return data[index];
}

TEST(AsanDeathTest, CatchesOutOfBoundsRead) {
    // `volatile` impide que el compilador vea el valor y resuelva el error al compilar: tiene
    // que pasar en ejecución, donde lo ve el sanitizer.
    volatile std::size_t index = 4;
    EXPECT_DEATH(static_cast<void>(read_at(index)), "AddressSanitizer: stack-buffer-overflow");
}

} // namespace
