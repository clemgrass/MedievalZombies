// UBSan detecta y aborta. Solo se compila con MZ_SANITIZE: sin él, este desborde es
// comportamiento indefinido silencioso y el test fallaría. La suite termina en
// SanitizerDeathTest, y por eso lleva la etiqueta `sanitizer`.

#include <gtest/gtest.h>

#include <limits>

namespace {

int add(int a, int b) { return a + b; }

TEST(UbSanitizerDeathTest, CatchesSignedOverflow) {
    // `volatile` impide que el compilador vea el valor y resuelva el error al compilar: tiene
    // que pasar en ejecución, donde lo ve el sanitizer.
    volatile int big = std::numeric_limits<int>::max();
    EXPECT_DEATH(static_cast<void>(add(big, 1)), "runtime error: signed integer overflow");
}

} // namespace
