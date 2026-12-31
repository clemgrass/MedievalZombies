// El corte corre dentro del frame, y ahí toda la memoria sale de las arenas. Este archivo
// reemplaza el operator new de todo el ejecutable por uno que cuenta, para comprobar que un
// corte entero no lo llama. (El código propio tampoco llama a malloc: lo revisa clang-tidy.)

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/slicing/cut.h"
#include "mz/slicing/piece_store.h"
#include "mz/slicing/pieces.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <new>

namespace {

std::size_t allocations = 0;

} // namespace

// ASan trae su propio operator new, una función por variante. Se reemplazan todas las que
// comparten el delete de abajo; si no, ASan vería memoria de su new liberada con free. Los de
// arreglos quedan como están, con su propio delete: el código propio no usa new[].
void *operator new(std::size_t size) {
    ++allocations;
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

namespace {

using mz::core::plane;

// Sin este, el de abajo pasaría aunque el contador no funcionara.
TEST(SlicingAllocationTest, TheCounterSeesAnAllocation) {
    const std::size_t before = allocations;
    // Por un puntero volátil: si no, el compilador puede quitar un new que nadie usa.
    int *volatile kept = std::make_unique<int>(1).release();
    const std::unique_ptr<int> owner{kept};
    EXPECT_EQ(allocations, before + 1);
}

TEST(SlicingAllocationTest, ACutTakesAllItsMemoryFromTheArenas) {
    mz::test::slicing_memory memory;
    const mz::test::test_mesh mesh = mz::test::torus(20, 10);
    const plane by{{0.0F, 1.0F, 0.0F}, 0.1F};
    // Todo lo del almacén se pide al crearlo, y eso pasa al iniciar el juego.
    mz::test::slicing_memory permanent;
    mz::slicing::piece_store store{permanent.m_out, std::uint32_t{64} << 10U, 8};

    const std::size_t before = allocations;
    const auto cut = mz::slicing::cut_mesh(mesh.view(), by, memory.m_out, memory.m_scratch);
    ASSERT_TRUE(cut.has_value());
    for (const mz::slicing::piece &one : cut.value().m_pieces) {
        store.destroy(store.create(cut.value(), one));
    }
    const std::size_t after = allocations;

    EXPECT_FALSE(cut.value().m_pieces.empty());
    EXPECT_EQ(after, before);
}

} // namespace
