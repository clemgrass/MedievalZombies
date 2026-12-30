#include "mz/input/press_buffer.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace {

using mz::input::press_buffer;

// En cuántos pasos seguidos vale una presión, contando el suyo.
std::uint32_t steps_pending(std::uint32_t window) {
    press_buffer buffer;
    std::uint32_t steps = 0;
    for (buffer.step(1, window); buffer.pending(); buffer.step(0, window)) {
        ++steps;
    }
    return steps;
}

TEST(PressBufferTest, StartsWithNothingPending) {
    press_buffer buffer;
    EXPECT_FALSE(buffer.pending());
    buffer.step(0, press_buffer::default_window);
    EXPECT_FALSE(buffer.pending());
}

TEST(PressBufferTest, APressLastsItsStepAndTheWindow) {
    EXPECT_EQ(steps_pending(press_buffer::default_window), 7U);
    EXPECT_EQ(steps_pending(1), 2U);
}

TEST(PressBufferTest, WithoutAWindowItOnlyLastsItsStep) { EXPECT_EQ(steps_pending(0), 1U); }

TEST(PressBufferTest, AnotherPressRestartsTheCount) {
    press_buffer buffer;
    buffer.step(1, 2);
    buffer.step(0, 2);
    buffer.step(1, 2);
    buffer.step(0, 2);
    buffer.step(0, 2);
    EXPECT_TRUE(buffer.pending());
    buffer.step(0, 2);
    EXPECT_FALSE(buffer.pending());
}

// Dos toques antes de poder esquivar son un solo esquive.
TEST(PressBufferTest, PressesDoNotAccumulate) {
    press_buffer buffer;
    buffer.step(2, press_buffer::default_window);
    buffer.step(1, press_buffer::default_window);
    EXPECT_TRUE(buffer.pending());

    buffer.consume();
    EXPECT_FALSE(buffer.pending());
    buffer.step(0, press_buffer::default_window);
    EXPECT_FALSE(buffer.pending());
}

TEST(PressBufferTest, AfterConsumingANewPressCounts) {
    press_buffer buffer;
    buffer.step(1, press_buffer::default_window);
    buffer.consume();
    buffer.step(1, press_buffer::default_window);
    EXPECT_TRUE(buffer.pending());
}

} // namespace
