// Un sistema que no sabe capturar el mouse. No se compila para Windows: el que no sabe es el driver
// offscreen de SDL, que ahí no existe, y el de Windows siempre puede.

#include "offscreen_test.h"

#include "mz/platform/context.h"
#include "mz/platform/window.h"

#include <gtest/gtest.h>

namespace {

using mz::platform::context;
using mz::platform::window;

class RawMouseFailureTest : public OffscreenTest {};

TEST_F(RawMouseFailureTest, SaysWhenTheSystemCannotCaptureIt) {
    context platform = started();
    window target = opened(platform);
    EXPECT_FALSE(target.set_relative_mouse(true));
    EXPECT_FALSE(mz::platform::last_error().empty());
}

} // namespace
