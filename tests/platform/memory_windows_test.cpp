// Lo que solo Windows rechaza al devolver memoria. No se compila para Linux: munmap acepta una
// parte de un bloque, y VirtualFree, solo el bloque entero.

#include "mz/platform/memory.h"

#include <gtest/gtest.h>

namespace {

using mz::platform::map_populated;
using mz::platform::mapping;
using mz::platform::page_size;
using mz::platform::unmap;

// Está alineado a una página, así que pasa el chequeo propio: el que se queja es el sistema.
TEST(UnmapWindowsDeathTest, BlockWithoutItsFirstPageAborts) {
    EXPECT_DEATH(
        {
            const mapping block = map_populated(2 * page_size());
            unmap({block.m_data + page_size(), page_size()});
        },
        "platform::unmap: VirtualFree falló");
}

} // namespace
