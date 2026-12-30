#include "mz/renderer/placement.h"

#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace {

using mz::renderer::covers;
using mz::renderer::place_image;
using mz::renderer::placement;

constexpr VkExtent2D game{.width = 640, .height = 360};

VkExtent2D window(std::uint32_t width, std::uint32_t height) {
    return {.width = width, .height = height};
}

void expect_rect(const VkRect2D &rect, VkOffset2D offset, VkExtent2D extent) {
    EXPECT_EQ(rect.offset.x, offset.x);
    EXPECT_EQ(rect.offset.y, offset.y);
    EXPECT_EQ(rect.extent.width, extent.width);
    EXPECT_EQ(rect.extent.height, extent.height);
}

// Las pantallas de 16:9 comunes: la imagen la cubre entera.
TEST(PlacementTest, AnExactFactorCoversTheWindow) {
    struct screen {
        VkExtent2D m_size;
        std::uint32_t m_factor;
    };
    for (const screen &each : {screen{.m_size = window(640, 360), .m_factor = 1},
                               screen{.m_size = window(1280, 720), .m_factor = 2},
                               screen{.m_size = window(1920, 1080), .m_factor = 3},
                               screen{.m_size = window(2560, 1440), .m_factor = 4},
                               screen{.m_size = window(3200, 1800), .m_factor = 5},
                               screen{.m_size = window(3840, 2160), .m_factor = 6}}) {
        SCOPED_TRACE(each.m_size.width);
        const placement placed = place_image(game, each.m_size);
        EXPECT_EQ(placed.m_factor, each.m_factor);
        expect_rect(placed.m_source, {.x = 0, .y = 0}, game);
        expect_rect(placed.m_target, {.x = 0, .y = 0}, each.m_size);
        EXPECT_TRUE(covers(placed, each.m_size));
    }
}

TEST(PlacementTest, WhatIsLeftOverIsSplitBetweenBothSides) {
    const placement placed = place_image(game, window(1366, 768));
    EXPECT_EQ(placed.m_factor, 2U);
    expect_rect(placed.m_source, {.x = 0, .y = 0}, game);
    expect_rect(placed.m_target, {.x = 43, .y = 24}, window(1280, 720));
    EXPECT_FALSE(covers(placed, window(1366, 768)));
}

TEST(PlacementTest, AnOddPixelGoesToTheRightAndBelow) {
    const placement placed = place_image(game, window(1283, 725));
    expect_rect(placed.m_target, {.x = 1, .y = 2}, window(1280, 720));
}

// Un píxel menos en cualquiera de los dos ejes, y el factor ya no cabe.
TEST(PlacementTest, TheSmallerAxisDecidesTheFactor) {
    EXPECT_EQ(place_image(game, window(1919, 1080)).m_factor, 2U);
    EXPECT_EQ(place_image(game, window(1920, 1079)).m_factor, 2U);
    EXPECT_EQ(place_image(game, window(5000, 720)).m_factor, 2U);
}

// Bordes en un solo eje: tampoco la cubre.
TEST(PlacementTest, BordersOnOneAxisAreBorders) {
    EXPECT_FALSE(covers(place_image(game, window(1280, 800)), window(1280, 800)));
    EXPECT_FALSE(covers(place_image(game, window(1300, 720)), window(1300, 720)));
}

TEST(PlacementTest, ASmallerWindowShowsTheCenter) {
    const placement placed = place_image(game, window(500, 301));
    EXPECT_EQ(placed.m_factor, 1U);
    expect_rect(placed.m_source, {.x = 70, .y = 29}, window(500, 301));
    expect_rect(placed.m_target, {.x = 0, .y = 0}, window(500, 301));
    EXPECT_TRUE(covers(placed, window(500, 301)));
}

TEST(PlacementTest, EachAxisIsPlacedOnItsOwn) {
    const placement placed = place_image(game, window(500, 800));
    EXPECT_EQ(placed.m_factor, 1U);
    expect_rect(placed.m_source, {.x = 70, .y = 0}, window(500, 360));
    expect_rect(placed.m_target, {.x = 0, .y = 220}, window(500, 360));
}

// Para cualquier ventana: lo que se copia mide justo el factor por lo que se lee, y nada se
// sale de la imagen ni de la ventana. Es lo que exige vkCmdBlitImage2.
TEST(PlacementTest, NothingFallsOutsideAnyWindow) {
    for (std::uint32_t width = 1; width < 2000; width += 13) {
        for (std::uint32_t height = 1; height < 1200; height += 11) {
            const placement placed = place_image(game, window(width, height));
            const VkRect2D &source = placed.m_source;
            const VkRect2D &target = placed.m_target;
            ASSERT_GE(source.extent.width, 1U);
            ASSERT_GE(source.extent.height, 1U);
            ASSERT_EQ(target.extent.width, source.extent.width * placed.m_factor);
            ASSERT_EQ(target.extent.height, source.extent.height * placed.m_factor);
            ASSERT_GE(source.offset.x, 0);
            ASSERT_GE(source.offset.y, 0);
            ASSERT_GE(target.offset.x, 0);
            ASSERT_GE(target.offset.y, 0);
            ASSERT_LE(static_cast<std::uint32_t>(source.offset.x) + source.extent.width,
                      game.width);
            ASSERT_LE(static_cast<std::uint32_t>(source.offset.y) + source.extent.height,
                      game.height);
            ASSERT_LE(static_cast<std::uint32_t>(target.offset.x) + target.extent.width, width);
            ASSERT_LE(static_cast<std::uint32_t>(target.offset.y) + target.extent.height, height);
        }
    }
}

} // namespace
