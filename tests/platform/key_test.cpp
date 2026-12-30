#include "mz/platform/key.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <set>
#include <string_view>

namespace {

using mz::platform::key;
using mz::platform::key_count;
using mz::platform::key_name;
using mz::platform::mouse_button;
using mz::platform::mouse_button_count;
using mz::platform::mouse_button_name;

// Lo que cabe en un archivo de texto sin comillas ni escapes.
bool is_file_safe(std::string_view name) {
    constexpr std::string_view allowed = "abcdefghijklmnopqrstuvwxyz0123456789_";
    return !name.empty() && name.find_first_not_of(allowed) == std::string_view::npos;
}

TEST(KeyNameTest, EveryNameCanGoInAFile) {
    for (std::size_t i = 0; i < key_count; ++i) {
        EXPECT_TRUE(is_file_safe(key_name(static_cast<key>(i)))) << "tecla " << i;
    }
    for (std::size_t i = 0; i < mouse_button_count; ++i) {
        EXPECT_TRUE(is_file_safe(mouse_button_name(static_cast<mouse_button>(i)))) << "botón " << i;
    }
}

// Las teclas y los botones comparten la línea del archivo: tampoco se repiten entre sí.
TEST(KeyNameTest, NoTwoNamesAreEqual) {
    std::set<std::string_view> names;
    for (std::size_t i = 0; i < key_count; ++i) {
        const std::string_view name = key_name(static_cast<key>(i));
        EXPECT_TRUE(names.insert(name).second) << name;
    }
    for (std::size_t i = 0; i < mouse_button_count; ++i) {
        const std::string_view name = mouse_button_name(static_cast<mouse_button>(i));
        EXPECT_TRUE(names.insert(name).second) << name;
    }
}

// Los controles por defecto del juego. Si uno de estos nombres cambia, los controles que
// alguien guardó dejan de valer.
TEST(KeyNameTest, TheDefaultControlsKeepTheirNames) {
    EXPECT_EQ(key_name(key::w), "w");
    EXPECT_EQ(key_name(key::a), "a");
    EXPECT_EQ(key_name(key::s), "s");
    EXPECT_EQ(key_name(key::d), "d");
    EXPECT_EQ(key_name(key::left_shift), "shift_izquierdo");
    EXPECT_EQ(key_name(key::e), "e");
    EXPECT_EQ(key_name(key::space), "espacio");
    EXPECT_EQ(key_name(key::q), "q");
    EXPECT_EQ(key_name(key::f), "f");
    EXPECT_EQ(key_name(key::escape), "escape");
    EXPECT_EQ(mouse_button_name(mouse_button::left), "mouse_izquierdo");
    EXPECT_EQ(mouse_button_name(mouse_button::right), "mouse_derecho");
}

} // namespace
