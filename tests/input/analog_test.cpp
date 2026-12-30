#include "mz/input/analog.h"

#include "mz/core/vec.h"
#include "mz/test/property.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

namespace {

using mz::core::vec2;
using mz::input::apply_dead_zone;
using mz::input::dead_zone;
using mz::input::mouse_degrees;
using mz::input::mouse_settings;
using mz::input::shape_stick;
using mz::input::stick_settings;
using mz::input::trigger_down;
using mz::input::trigger_thresholds;

constexpr float tolerance = 1e-5F;

void expect_near(vec2 actual, vec2 expected) {
    EXPECT_NEAR(actual.m_x, expected.m_x, tolerance);
    EXPECT_NEAR(actual.m_y, expected.m_y, tolerance);
}

// Un stick hacia la derecha que recorrió esta parte de lo que hay entre las dos zonas muertas de
// partida, 0,20 y 0,95.
vec2 at_travel(float travel) { return {0.20F + 0.75F * travel, 0.0F}; }

// Una dirección al azar, de largo 1.
vec2 random_direction(mz::test::property_rng &rng) {
    const float angle = rng.next_float(0.0F, 2.0F * std::numbers::pi_v<float>);
    return {std::cos(angle), std::sin(angle)};
}

stick_settings random_settings(mz::test::property_rng &rng) {
    stick_settings settings;
    settings.m_dead_zone = {.m_inner = rng.next_float(0.0F, 0.5F),
                            .m_outer = rng.next_float(0.0F, 0.4F)};
    settings.m_exponent = rng.next_float(1.0F, 3.0F);
    settings.m_sensitivity = rng.next_float(mz::input::min_sensitivity, mz::input::max_sensitivity);
    return settings;
}

// --- La zona muerta ---------------------------------------------------------------------

TEST(DeadZoneTest, InsideTheInnerZoneThereIsNothing) {
    expect_near(apply_dead_zone({0.0F, 0.0F}, {}), {0.0F, 0.0F});
    expect_near(apply_dead_zone({0.19F, 0.0F}, {}), {0.0F, 0.0F});
    expect_near(apply_dead_zone({-0.13F, 0.13F}, {}), {0.0F, 0.0F});
}

TEST(DeadZoneTest, TheOutputStartsAtZeroWithoutAJump) {
    EXPECT_NEAR(mz::core::length(apply_dead_zone({0.2001F, 0.0F}, {})), 0.0F, 0.001F);
}

TEST(DeadZoneTest, TheTravelBetweenTheZonesIsStretched) {
    expect_near(apply_dead_zone(at_travel(0.5F), {}), {0.5F, 0.0F});
    expect_near(apply_dead_zone(at_travel(0.9F), {}), {0.9F, 0.0F});
}

TEST(DeadZoneTest, FullTravelIsOneFromTheOuterZoneOn) {
    expect_near(apply_dead_zone({0.95F, 0.0F}, {}), {1.0F, 0.0F});
    expect_near(apply_dead_zone({0.0F, -1.0F}, {}), {0.0F, -1.0F});
}

// Un stick puede dar 1 en los dos ejes a la vez, que es un vector de largo 1,41.
TEST(DeadZoneTest, ADiagonalNeverGoesPastOne) {
    const float half_sqrt2 = std::numbers::sqrt2_v<float> / 2.0F;
    expect_near(apply_dead_zone({1.0F, -1.0F}, {}), {half_sqrt2, -half_sqrt2});
}

// Una zona muerta por eje borraría Y, que mide menos de 0,20, y el stick apuntaría a la derecha.
TEST(DeadZoneTest, ASmallComponentIsNotLost) {
    const vec2 result = apply_dead_zone({0.28F, 0.14F}, {});
    EXPECT_GT(result.m_y, 0.0F);
    EXPECT_NEAR(result.m_x, 2.0F * result.m_y, tolerance);
}

TEST(DeadZoneTest, WithoutZonesTheStickIsUntouched) {
    constexpr dead_zone none{.m_inner = 0.0F, .m_outer = 0.0F};
    expect_near(apply_dead_zone({0.0F, 0.0F}, none), {0.0F, 0.0F});
    expect_near(apply_dead_zone({0.3F, -0.4F}, none), {0.3F, -0.4F});
}

// --- El stick entero --------------------------------------------------------------------

TEST(ShapeStickTest, AStickAtRestGivesNothing) {
    expect_near(shape_stick({0.0F, 0.0F}, {}), {0.0F, 0.0F});
    expect_near(shape_stick({0.1F, -0.1F}, {}), {0.0F, 0.0F});
}

TEST(ShapeStickTest, TheCurveRaisesTheTravelToTheExponent) {
    stick_settings settings;
    expect_near(shape_stick(at_travel(0.5F), settings), {0.25F, 0.0F});
    settings.m_exponent = 1.0F;
    expect_near(shape_stick(at_travel(0.5F), settings), {0.5F, 0.0F});
    settings.m_exponent = 3.0F;
    expect_near(shape_stick(at_travel(0.5F), settings), {0.125F, 0.0F});
}

// A la mitad del recorrido la curva da 1/4. Con s, sale (s/4) / (1 + (s − 1)/4).
TEST(ShapeStickTest, TheSensitivityChangesTheMiddleOfTheTravel) {
    stick_settings settings;
    settings.m_sensitivity = 4.0F;
    expect_near(shape_stick(at_travel(0.5F), settings), {4.0F / 7.0F, 0.0F});
    settings.m_sensitivity = 0.25F;
    expect_near(shape_stick(at_travel(0.5F), settings), {1.0F / 13.0F, 0.0F});
}

TEST(ShapeStickTest, NearTheCenterTheSensitivityMultiplies) {
    stick_settings settings;
    settings.m_exponent = 1.0F;
    settings.m_sensitivity = 4.0F;
    EXPECT_NEAR(shape_stick(at_travel(0.001F), settings).m_x, 0.004F, 0.0001F);
    settings.m_sensitivity = 0.25F;
    EXPECT_NEAR(shape_stick(at_travel(0.001F), settings).m_x, 0.00025F, 0.0001F);
}

TEST(ShapeStickTest, EachAxisIsInvertedOnItsOwn) {
    const vec2 stick{0.6F, -0.8F};
    stick_settings settings;
    expect_near(shape_stick(stick, settings), {0.6F, -0.8F});
    settings.m_invert = {.m_x = true, .m_y = false};
    expect_near(shape_stick(stick, settings), {-0.6F, -0.8F});
    settings.m_invert = {.m_x = false, .m_y = true};
    expect_near(shape_stick(stick, settings), {0.6F, 0.8F});
}

TEST(ShapeStickProperty, FullTravelIsOneWithAnySettings) {
    mz::test::property_rng rng;
    for (int i = 0; i < 1000; ++i) {
        const vec2 direction = random_direction(rng);
        const vec2 result = shape_stick(direction, random_settings(rng));
        expect_near(result, direction);
    }
}

TEST(ShapeStickProperty, TheDirectionNeverChanges) {
    mz::test::property_rng rng;
    for (int i = 0; i < 1000; ++i) {
        const vec2 direction = random_direction(rng);
        const vec2 stick = direction * rng.next_float(0.0F, 1.4F);
        const vec2 result = shape_stick(stick, random_settings(rng));
        // El mismo vector, si apunta igual: su largo por la dirección.
        expect_near(result, direction * mz::core::length(result));
    }
}

TEST(ShapeStickProperty, MoreTravelNeverGivesLess) {
    mz::test::property_rng rng;
    for (int i = 0; i < 1000; ++i) {
        const vec2 direction = random_direction(rng);
        const stick_settings settings = random_settings(rng);
        const float less = rng.next_float(0.0F, 1.4F);
        const float more = rng.next_float(less, 1.5F);
        EXPECT_LE(mz::core::length(shape_stick(direction * less, settings)),
                  mz::core::length(shape_stick(direction * more, settings)) + tolerance);
    }
}

// --- El mouse ---------------------------------------------------------------------------

TEST(MouseDegreesTest, EachCountIsWorthTheSameDegrees) {
    const mouse_settings settings{.m_degrees_per_count = 0.05F};
    expect_near(mouse_degrees(0, 0, settings), {0.0F, 0.0F});
    expect_near(mouse_degrees(100, -40, settings), {5.0F, -2.0F});
}

TEST(MouseDegreesTest, TheSensitivityMultiplies) {
    mouse_settings settings{.m_degrees_per_count = 0.05F, .m_sensitivity = 4.0F};
    expect_near(mouse_degrees(100, -40, settings), {20.0F, -8.0F});
    settings.m_sensitivity = 0.25F;
    expect_near(mouse_degrees(100, -40, settings), {1.25F, -0.5F});
}

TEST(MouseDegreesTest, EachAxisIsInvertedOnItsOwn) {
    mouse_settings settings{.m_degrees_per_count = 0.05F};
    settings.m_invert = {.m_x = true, .m_y = false};
    expect_near(mouse_degrees(100, -40, settings), {-5.0F, -2.0F});
    settings.m_invert = {.m_x = false, .m_y = true};
    expect_near(mouse_degrees(100, -40, settings), {5.0F, 2.0F});
}

// --- Los gatillos -----------------------------------------------------------------------

TEST(TriggerDownTest, ItGoesDownAtThePressThreshold) {
    EXPECT_FALSE(trigger_down(false, 0.0F, {}));
    EXPECT_FALSE(trigger_down(false, 0.29F, {}));
    EXPECT_TRUE(trigger_down(false, 0.30F, {}));
    EXPECT_TRUE(trigger_down(false, 1.0F, {}));
}

TEST(TriggerDownTest, ItGoesUpAtTheReleaseThreshold) {
    EXPECT_TRUE(trigger_down(true, 1.0F, {}));
    EXPECT_TRUE(trigger_down(true, 0.21F, {}));
    EXPECT_FALSE(trigger_down(true, 0.20F, {}));
    EXPECT_FALSE(trigger_down(true, 0.0F, {}));
}

TEST(TriggerDownTest, TremblingBetweenTheThresholdsChangesNothing) {
    bool pressed = true;
    bool released = false;
    for (int i = 0; i < 10; ++i) {
        const float value = i % 2 == 0 ? 0.21F : 0.29F;
        pressed = trigger_down(pressed, value, {});
        released = trigger_down(released, value, {});
        EXPECT_TRUE(pressed);
        EXPECT_FALSE(released);
    }
}

// Con 0 para soltar, solo suelta en reposo: es el mínimo que todavía funciona.
TEST(TriggerDownTest, TheThresholdsCanBeChanged) {
    constexpr trigger_thresholds thresholds{.m_press = 1.0F, .m_release = 0.0F};
    EXPECT_FALSE(trigger_down(false, 0.99F, thresholds));
    EXPECT_TRUE(trigger_down(false, 1.0F, thresholds));
    EXPECT_TRUE(trigger_down(true, 0.01F, thresholds));
    EXPECT_FALSE(trigger_down(true, 0.0F, thresholds));
}

// --- Los valores imposibles -------------------------------------------------------------

#ifndef NDEBUG
void shape_with(const stick_settings &settings) {
    static_cast<void>(shape_stick({0.5F, 0.0F}, settings));
}

void press_with(const trigger_thresholds &thresholds) {
    static_cast<void>(trigger_down(false, 0.5F, thresholds));
}

TEST(DeadZoneDeathTest, TheZonesLeaveSomeTravel) {
    EXPECT_DEATH(static_cast<void>(apply_dead_zone({}, {.m_inner = 0.5F, .m_outer = 0.5F})),
                 "zona muerta");
    EXPECT_DEATH(static_cast<void>(apply_dead_zone({}, {.m_inner = -0.1F, .m_outer = 0.0F})),
                 "zona muerta");
    EXPECT_DEATH(static_cast<void>(apply_dead_zone({}, {.m_inner = 0.1F, .m_outer = -0.1F})),
                 "zona muerta");
}

TEST(ShapeStickDeathTest, TheExponentIsPositive) {
    EXPECT_DEATH(shape_with({.m_exponent = 0.0F}), "exponente");
}

TEST(ShapeStickDeathTest, TheSensitivityIsInItsRange) {
    EXPECT_DEATH(shape_with({.m_sensitivity = 0.2F}), "sensibilidad");
    EXPECT_DEATH(shape_with({.m_sensitivity = 4.1F}), "sensibilidad");
}

TEST(MouseDegreesDeathTest, ACountIsWorthSomething) {
    EXPECT_DEATH(static_cast<void>(mouse_degrees(1, 1, {})), "grados por cuenta");
}

TEST(MouseDegreesDeathTest, TheSensitivityIsInItsRange) {
    EXPECT_DEATH(static_cast<void>(
                     mouse_degrees(1, 1, {.m_degrees_per_count = 0.05F, .m_sensitivity = 0.0F})),
                 "sensibilidad");
}

TEST(TriggerDownDeathTest, ItCanBePressedAndReleased) {
    EXPECT_DEATH(press_with({.m_press = 0.3F, .m_release = 0.3F}), "umbral");
    EXPECT_DEATH(press_with({.m_press = 0.3F, .m_release = -0.1F}), "umbral");
    EXPECT_DEATH(press_with({.m_press = 1.1F, .m_release = 0.2F}), "umbral");
}
#endif

} // namespace
