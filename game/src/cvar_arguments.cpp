#include "cvar_arguments.h"

#include "mz/core/cvar.h"

#include <array>
#include <cstdio>
#include <optional>
#include <string_view>

namespace mz::game {

namespace {

void print(std::string_view text) {
    std::fprintf(stderr, "%.*s", static_cast<int>(text.size()), text.data());
}

} // namespace

bool apply_cvars(std::span<const char *const> arguments) {
    std::array<char, 512> buffer{};
    const std::optional<core::cvar_failure> failure =
        core::apply_cvar_arguments(core::all_cvars(), arguments, buffer);
    if (!failure) {
        return true;
    }
    print(failure->m_message);
    print("\n");
    if (failure->m_error == core::cvar_error::unknown_name) {
        print("Las que hay:\n");
        for (const core::cvar_base *each = core::all_cvars().first(); each != nullptr;
             each = each->next()) {
            print("  ");
            print(each->name());
            print("  ");
            print(each->description());
            print("\n");
        }
    }
    return false;
}

} // namespace mz::game
