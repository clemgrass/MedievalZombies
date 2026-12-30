// Las CVars como quedan en release: constantes. Los tests corren en debug, y esta es la única forma
// de probar ese lado sin correr la suite en release.
//
// Solo incluye mz/core/cvar.h: otro header que declare CVars tendría aquí otro contenido que en el
// resto de la suite, y eso rompe la regla de una sola definición.

#undef MZ_CVARS
#define MZ_CVARS 0
#include "mz/core/cvar.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <type_traits>

namespace {

using mz::core::cvar;
using mz::core::cvar_affects;

MZ_CVAR cvar<float> radius{{.m_name = "test.radius",
                            .m_default = 3.0F,
                            .m_min = 1.0F,
                            .m_max = 3.5F,
                            .m_affects = cvar_affects::presentation,
                            .m_description = "Un número"}};
MZ_CVAR cvar<std::int32_t> window{{.m_name = "test.window",
                                   .m_default = 6,
                                   .m_min = 0,
                                   .m_max = 60,
                                   .m_affects = cvar_affects::simulation,
                                   .m_description = "Un entero"}};
MZ_CVAR cvar<bool> affine{{.m_name = "test.affine",
                           .m_default = true,
                           .m_affects = cvar_affects::presentation,
                           .m_description = "Un booleano"}};

// Sirven donde C++ pide una constante: eso es lo que deja al compilador optimizar con el valor.
static_assert(radius.get() > 2.9F && radius.get() < 3.1F);
static_assert(affine.get());

// No guardan el nombre, los límites ni la descripción.
static_assert(sizeof(radius) == sizeof(float));
static_assert(sizeof(affine) == sizeof(bool));
static_assert(std::is_const_v<decltype(window)>);

TEST(CvarConstantTest, IsAConstantWithItsDefault) {
    constexpr std::array<int, window.get()> steps{};
    EXPECT_EQ(steps.size(), 6U);
    EXPECT_EQ(window.get(), 6);
}

} // namespace
