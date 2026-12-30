// MZ_ZONE y MZ_TRACE_ONLY en debug: las dos le pasan a la traza la función que las llama.
//
// Este archivo pone su propia trace_function, que anota cada llamada. El enlazador usa esta y no
// la de engine_core: de una biblioteca estática solo toma los archivos que definen algo que
// todavía falta, y src/zone_trace.cpp no define nada más.
//
// Solo se compila en los presets con la traza (tests/core/CMakeLists.txt).

#include "mz/core/zone.h"

#include <gtest/gtest.h>

#include <source_location>
#include <string>
#include <vector>

namespace {

std::vector<std::string> &traced() {
    static std::vector<std::string> names;
    return names;
}

} // namespace

namespace mz::core::detail {

void trace_function(const std::source_location &where) {
    traced().emplace_back(where.function_name());
}

} // namespace mz::core::detail

namespace {

void inner_element() { MZ_TRACE_ONLY(); }

void outer_step() {
    MZ_ZONE();
    inner_element();
    inner_element();
}

class ZoneTraceTest : public testing::Test {
protected:
    void SetUp() override { traced().clear(); }
};

TEST_F(ZoneTraceTest, BothVariantsTraceTheirFunctionInCallOrder) {
    outer_step();

    ASSERT_EQ(traced().size(), 3U);
    EXPECT_NE(traced()[0].find("outer_step"), std::string::npos) << traced()[0];
    EXPECT_NE(traced()[1].find("inner_element"), std::string::npos) << traced()[1];
    EXPECT_NE(traced()[2].find("inner_element"), std::string::npos) << traced()[2];
}

// El fin de un frame y un número no son funciones: no son parte del flujo que dibuja un diagrama.
TEST_F(ZoneTraceTest, TheFrameMarkAndThePlotsAreNotTraced) {
    MZ_FRAME_MARK();
    MZ_PLOT("alfa", 0.5F);
    EXPECT_TRUE(traced().empty());
}

} // namespace
