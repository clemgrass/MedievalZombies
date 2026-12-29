// El corte corre dentro del frame, y ahí toda la memoria sale de las arenas. Este archivo
// reemplaza el operator new de todo el ejecutable por uno que cuenta, para comprobar que un
// corte entero no lo llama. (El código propio tampoco llama a malloc: lo revisa clang-tidy.)

#include "test_meshes.h"

#include "mz/core/plane.h"
#include "mz/slicing/cap.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/contours.h"
#include "mz/slicing/pieces.h"
#include "mz/slicing/section.h"
#include "mz/slicing/split.h"

#include <gtest/gtest.h>

#include <cstddef>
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

    const std::size_t before = allocations;
    const auto distances = mz::slicing::classify_vertices(mesh.view(), by, memory.m_out);
    const auto section =
        mz::slicing::find_section(mesh.view(), distances, memory.m_out, memory.m_scratch);
    const auto contours =
        mz::slicing::chain_contours(mesh.view(), section, memory.m_out, memory.m_scratch);
    ASSERT_TRUE(contours.has_value());
    const auto caps =
        mz::slicing::cap_contours(by, section, contours.value(), memory.m_out, memory.m_scratch);
    const auto split = mz::slicing::split_triangles(mesh.view(), distances, section, memory.m_out,
                                                    memory.m_scratch);
    const auto pieces = mz::slicing::build_pieces(mesh.view(), distances, section, caps, split,
                                                  memory.m_out, memory.m_scratch);
    const std::size_t after = allocations;

    EXPECT_FALSE(contours.value().m_contours.empty());
    EXPECT_FALSE(caps.m_triangles.empty());
    EXPECT_FALSE(split.m_triangles.empty());
    ASSERT_TRUE(pieces.has_value());
    EXPECT_FALSE(pieces.value().m_pieces.empty());
    EXPECT_EQ(after, before);
}

} // namespace
