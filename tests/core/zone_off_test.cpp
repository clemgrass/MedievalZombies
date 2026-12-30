// Las macros de zona como quedan en release: con las dos herramientas apagadas. Los tests corren
// en debug, y esta es la única forma de probar ese lado sin correr la suite en release.
//
// Solo incluye mz/core/zone.h: otro header con funciones inline que usen las macros tendría aquí
// un cuerpo distinto que en el resto de la suite, y eso rompe la regla de una sola definición.

#undef MZ_TRACY
#undef MZ_FUNCTION_TRACE
#define MZ_TRACY 0
#define MZ_FUNCTION_TRACE 0
#include "mz/core/zone.h"

#include <gtest/gtest.h>

namespace {

// Solo una macro vacía entra en una expresión constante: ni la traza (una llamada que no es
// constexpr) ni una zona de Tracy (un objeto con destructor) pueden.
constexpr int step_with_every_macro() {
    MZ_ZONE();
    MZ_TRACE_ONLY();
    MZ_FRAME_MARK();
    MZ_PLOT("alfa", 0.5F);
    return 7;
}

TEST(ZoneOffTest, DisabledMacrosLeaveNothingToRun) {
    constexpr int result = step_with_every_macro();
    EXPECT_EQ(result, 7);
}

} // namespace
