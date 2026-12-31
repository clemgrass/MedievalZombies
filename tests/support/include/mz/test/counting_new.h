#pragma once

// Cuenta cuántas veces se llama a operator new, para comprobar que lo que corre dentro del frame no
// pide memoria: toda sale de las arenas. (El código propio tampoco llama a malloc: lo revisa
// clang-tidy.)
//
// Reemplaza el operator new de todo el ejecutable, así que lo incluye un solo .cpp de cada uno.

#include <cstddef>
#include <cstdlib>
#include <new>

namespace mz::test {

inline std::size_t allocations = 0;

} // namespace mz::test

// ASan trae su propio operator new, una función por variante. Se reemplazan todas las que
// comparten el delete de abajo; si no, ASan vería memoria de su new liberada con free. Los de
// arreglos quedan como están, con su propio delete: el código propio no usa new[].
void *operator new(std::size_t size) {
    ++mz::test::allocations;
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc): es el operator new, no hay otro debajo.
    void *memory = std::malloc(size == 0 ? 1 : size);
    if (memory == nullptr) {
        std::abort();
    }
    return memory;
}
void *operator new(std::size_t size, const std::nothrow_t & /*tag*/) noexcept {
    return operator new(size);
}
// NOLINTNEXTLINE(cppcoreguidelines-no-malloc): la pareja del de arriba.
void operator delete(void *memory) noexcept { std::free(memory); }
// NOLINTNEXTLINE(cppcoreguidelines-no-malloc): la pareja del de arriba.
void operator delete(void *memory, std::size_t /*size*/) noexcept { std::free(memory); }
