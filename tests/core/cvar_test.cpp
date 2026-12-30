// Las CVars como quedan en los builds de desarrollo: registradas y editables. Cómo quedan en
// release está en cvar_constant_test.cpp.
//
// Casi todos los tests usan su propio registro, para no compartir nombres. El global se prueba
// una vez, con una CVar declarada como en el juego.

#include "mz/core/cvar.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mz::core::all_cvars;
using mz::core::apply_cvar_arguments;
using mz::core::cvar;
using mz::core::cvar_affects;
using mz::core::cvar_base;
using mz::core::cvar_error;
using mz::core::cvar_failure;
using mz::core::cvar_registry;
using mz::core::cvar_spec;
using mz::core::cvar_type;
using mz::core::set_from_text;

MZ_CVAR cvar<float> declared_like_in_the_game{{.m_name = "test.declared",
                                               .m_default = 2.5F,
                                               .m_min = 0.0F,
                                               .m_max = 5.0F,
                                               .m_affects = cvar_affects::presentation,
                                               .m_description = "Una CVar global"}};

cvar_spec<float> radius_spec() {
    return {.m_name = "camera.radius",
            .m_default = 3.0F,
            .m_min = 1.0F,
            .m_max = 3.5F,
            .m_affects = cvar_affects::presentation,
            .m_description = "Distancia al centro, en metros"};
}

cvar_spec<std::int32_t> window_spec(std::string_view name = "combat.window") {
    return {.m_name = name,
            .m_default = 6,
            .m_min = -2,
            .m_max = 60,
            .m_affects = cvar_affects::simulation,
            .m_description = "Ancho de la ventana, en pasos"};
}

cvar_spec<bool> affine_spec() {
    return {.m_name = "render.affine",
            .m_default = false,
            .m_affects = cvar_affects::presentation,
            .m_description = "Texturas afines"};
}

std::vector<std::string> names_in(const cvar_registry &registry) {
    std::vector<std::string> names;
    for (const cvar_base *each = registry.first(); each != nullptr; each = each->next()) {
        names.emplace_back(each->name());
    }
    return names;
}

TEST(CvarTest, StartsWithItsDefault) {
    cvar_registry registry;
    const cvar<float> radius{radius_spec(), registry};
    const cvar<std::int32_t> window{window_spec(), registry};
    const cvar<bool> affine{affine_spec(), registry};
    EXPECT_FLOAT_EQ(radius.get(), 3.0F);
    EXPECT_EQ(window.get(), 6);
    EXPECT_FALSE(affine.get());
}

TEST(CvarTest, KeepsWhatItsDeclarationSays) {
    cvar_registry registry;
    const cvar<std::int32_t> window{window_spec(), registry};
    EXPECT_EQ(window.name(), "combat.window");
    EXPECT_EQ(window.description(), "Ancho de la ventana, en pasos");
    EXPECT_EQ(window.affects(), cvar_affects::simulation);
    EXPECT_EQ(window.type(), cvar_type::integer);
    EXPECT_EQ(window.min(), -2);
    EXPECT_EQ(window.max(), 60);
}

TEST(CvarTest, KnowsItsType) {
    cvar_registry registry;
    const cvar<float> radius{radius_spec(), registry};
    const cvar<bool> affine{affine_spec(), registry};
    EXPECT_EQ(radius.type(), cvar_type::number);
    EXPECT_EQ(affine.type(), cvar_type::boolean);
}

TEST(CvarTest, SetChangesTheValueUpToItsLimits) {
    cvar_registry registry;
    cvar<float> radius{radius_spec(), registry};
    EXPECT_TRUE(radius.set(1.0F));
    EXPECT_FLOAT_EQ(radius.get(), 1.0F);
    EXPECT_TRUE(radius.set(3.5F));
    EXPECT_FLOAT_EQ(radius.get(), 3.5F);
}

TEST(CvarTest, SetOutsideTheLimitsKeepsTheValue) {
    cvar_registry registry;
    cvar<std::int32_t> window{window_spec(), registry};
    EXPECT_FALSE(window.set(-3));
    EXPECT_FALSE(window.set(61));
    EXPECT_EQ(window.get(), 6);
}

// NaN no es menor ni mayor que ningún límite: comparar mal lo dejaría pasar.
TEST(CvarTest, NanIsOutsideAnyLimits) {
    cvar_registry registry;
    cvar<float> radius{radius_spec(), registry};
    EXPECT_FALSE(radius.set(std::numeric_limits<float>::quiet_NaN()));
    EXPECT_FLOAT_EQ(radius.get(), 3.0F);
}

TEST(CvarTest, ABooleanTakesBothValues) {
    cvar_registry registry;
    cvar<bool> affine{affine_spec(), registry};
    EXPECT_TRUE(affine.set(true));
    EXPECT_TRUE(affine.get());
    EXPECT_TRUE(affine.set(false));
    EXPECT_FALSE(affine.get());
}

TEST(CvarRegistryTest, FindsByNameAndOnlyByTheWholeName) {
    cvar_registry registry;
    const cvar<float> radius{radius_spec(), registry};
    const cvar<std::int32_t> window{window_spec(), registry};
    EXPECT_EQ(registry.find("camera.radius"), &radius);
    EXPECT_EQ(registry.find("combat.window"), &window);
    EXPECT_EQ(registry.find("camera"), nullptr);
    EXPECT_EQ(registry.find("zzz"), nullptr);
}

TEST(CvarRegistryTest, WithoutCvarsFindsNothing) {
    const cvar_registry registry;
    EXPECT_EQ(registry.first(), nullptr);
    EXPECT_EQ(registry.find("camera.radius"), nullptr);
}

// Los archivos se inicializan en un orden que C++ no define: la lista no puede depender de él.
TEST(CvarRegistryTest, IsSortedByNameWhateverTheOrderOfRegistration) {
    std::array<std::string_view, 4> order{"a.one", "a.two", "b.one", "c.one"};
    const std::vector<std::string> sorted{order.begin(), order.end()};
    do {
        cvar_registry registry;
        const cvar<std::int32_t> first{window_spec(order[0]), registry};
        const cvar<std::int32_t> second{window_spec(order[1]), registry};
        const cvar<std::int32_t> third{window_spec(order[2]), registry};
        const cvar<std::int32_t> fourth{window_spec(order[3]), registry};
        EXPECT_EQ(names_in(registry), sorted);
    } while (std::ranges::next_permutation(order).found);
}

TEST(CvarRegistryTest, AGlobalCvarIsInTheGlobalRegistry) {
    EXPECT_EQ(all_cvars().find("test.declared"), &declared_like_in_the_game);
    EXPECT_FLOAT_EQ(declared_like_in_the_game.get(), 2.5F);
}

TEST(CvarRegistryDeathTest, ARepeatedNameAborts) {
    cvar_registry registry;
    const cvar<float> radius{radius_spec(), registry};
    const cvar<std::int32_t> window{window_spec(), registry};
    EXPECT_DEATH((cvar<std::int32_t>{window_spec("camera.radius"), registry}),
                 "\"camera\\.radius\".*repetid");
    EXPECT_DEATH((cvar<std::int32_t>{window_spec("combat.window"), registry}),
                 "\"combat\\.window\".*repetid");
}

TEST(CvarDeathTest, ADefaultOutsideItsLimitsAborts) {
    cvar_registry registry;
    cvar_spec<float> wrong = radius_spec();
    wrong.m_default = 4.0F;
    EXPECT_DEATH((cvar<float>{wrong, registry}), "\"camera\\.radius\".*fuera de sus límites");
}

// Con un "=" o un espacio, --cvar no podría nombrarla.
TEST(CvarDeathTest, ANameThatCannotBeTypedAborts) {
    cvar_registry registry;
    for (const std::string_view name : {"", "camera radius", "camera=radius", "Camera", "a{"}) {
        EXPECT_DEATH((cvar<std::int32_t>{window_spec(name), registry}), "nombre de CVar inválido");
    }
}

TEST(CvarTest, ANameTakesDigitsAndUnderscores) {
    cvar_registry registry;
    const cvar<std::int32_t> window{window_spec("zombie_2.window_90"), registry};
    EXPECT_EQ(registry.find("zombie_2.window_90"), &window);
}

// Lo que escribe una persona: `--cvar nombre=valor`.
class CvarTextTest : public testing::Test {
protected:
    std::optional<cvar_failure> set(std::string_view assignment) {
        return set_from_text(m_registry, assignment, m_buffer);
    }

    std::optional<cvar_failure> apply(const std::vector<const char *> &arguments) {
        return apply_cvar_arguments(m_registry, arguments, m_buffer);
    }

    static void expect_failure(const std::optional<cvar_failure> &failure, cvar_error error,
                               std::string_view text) {
        if (!failure) {
            FAIL() << "no falló, y el mensaje tenía que decir: " << text;
        }
        EXPECT_EQ(failure->m_error, error);
        EXPECT_NE(failure->m_message.find(text), std::string_view::npos)
            << "el mensaje es: " << failure->m_message;
    }

    cvar_registry m_registry;
    cvar<float> m_radius{radius_spec(), m_registry};
    cvar<std::int32_t> m_window{window_spec(), m_registry};
    cvar<bool> m_affine{affine_spec(), m_registry};
    std::array<char, 256> m_buffer{};
};

TEST_F(CvarTextTest, ChangesEachType) {
    EXPECT_FALSE(set("camera.radius=1.25").has_value());
    EXPECT_FALSE(set("combat.window=-2").has_value());
    EXPECT_FALSE(set("render.affine=true").has_value());
    EXPECT_FLOAT_EQ(m_radius.get(), 1.25F);
    EXPECT_EQ(m_window.get(), -2);
    EXPECT_TRUE(m_affine.get());
    EXPECT_FALSE(set("render.affine=false").has_value());
    EXPECT_FALSE(m_affine.get());
}

TEST_F(CvarTextTest, ANumberDoesNotNeedDecimals) {
    EXPECT_FALSE(set("camera.radius=2").has_value());
    EXPECT_FLOAT_EQ(m_radius.get(), 2.0F);
}

TEST_F(CvarTextTest, AnUnknownNameSaysWhichOne) {
    expect_failure(set("camera.radios=2"), cvar_error::unknown_name, "camera.radios");
}

TEST_F(CvarTextTest, WithoutAnEqualsSignSaysTheFormat) {
    expect_failure(set("camera.radius"), cvar_error::missing_value, "nombre=valor");
}

TEST_F(CvarTextTest, OutsideTheLimitsSaysTheLimits) {
    expect_failure(set("camera.radius=9"), cvar_error::out_of_range, "entre 1 y 3.5");
    expect_failure(set("combat.window=61"), cvar_error::out_of_range, "entre -2 y 60");
    EXPECT_FLOAT_EQ(m_radius.get(), 3.0F);
    EXPECT_EQ(m_window.get(), 6);
}

TEST_F(CvarTextTest, NanAndInfinityAreOutsideTheLimits) {
    expect_failure(set("camera.radius=nan"), cvar_error::out_of_range, "nan");
    expect_failure(set("camera.radius=inf"), cvar_error::out_of_range, "inf");
}

// "2,5" es la trampa: leer solo el principio daría 2 sin avisar.
TEST_F(CvarTextTest, ATextOfAnotherTypeIsRejectedWhole) {
    for (const std::string_view text : {"", "abc", "2,5", "2 ", " 2", "0x2", "1e99"}) {
        expect_failure(set("camera.radius=" + std::string{text}), cvar_error::wrong_type,
                       "un número, con punto");
    }
    for (const std::string_view text : {"", "abc", "2.5", "99999999999"}) {
        expect_failure(set("combat.window=" + std::string{text}), cvar_error::wrong_type,
                       "un entero");
    }
    for (const std::string_view text : {"", "1", "TRUE", "truex"}) {
        expect_failure(set("render.affine=" + std::string{text}), cvar_error::wrong_type,
                       "true o false");
    }
    EXPECT_FLOAT_EQ(m_radius.get(), 3.0F);
    EXPECT_EQ(m_window.get(), 6);
    EXPECT_FALSE(m_affine.get());
}

TEST_F(CvarTextTest, AMessageThatDoesNotFitIsCut) {
    const std::string long_name(1000, 'x');
    const std::optional<cvar_failure> failure = set(long_name + "=1");
    if (!failure) {
        FAIL() << "una CVar que no existe no falló";
    }
    EXPECT_EQ(failure->m_message.size(), m_buffer.size());
}

TEST_F(CvarTextTest, ArgumentsApplyInOrder) {
    EXPECT_FALSE(apply({}).has_value());
    EXPECT_FALSE(apply({"--cvar", "camera.radius=2", "--cvar", "combat.window=10", "--cvar",
                        "camera.radius=1.5"})
                     .has_value());
    EXPECT_FLOAT_EQ(m_radius.get(), 1.5F);
    EXPECT_EQ(m_window.get(), 10);
}

TEST_F(CvarTextTest, ArgumentsStopAtTheFirstFailure) {
    expect_failure(apply({"--cvar", "nope=1", "--cvar", "combat.window=10"}),
                   cvar_error::unknown_name, "nope");
    EXPECT_EQ(m_window.get(), 6);
}

TEST_F(CvarTextTest, CvarWithoutAnAssignmentSaysTheFormat) {
    expect_failure(apply({"--cvar"}), cvar_error::missing_value, "nombre=valor");
}

// Un --cvar mal escrito tampoco puede pasar en silencio.
TEST_F(CvarTextTest, AnUnknownArgumentSaysWhichOne) {
    expect_failure(apply({"--cvra", "combat.window=10"}), cvar_error::unknown_argument, "--cvra");
}

} // namespace
