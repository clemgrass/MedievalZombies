#include "mz/core/cvar.h"

#include <charconv>
#include <cstddef>
#include <format>
#include <system_error>
#include <utility>

namespace mz::core {

namespace {

// constinit: ya está listo al cargar el programa, antes de que se construya la primera CVar. Sin
// eso, una CVar de otro archivo podría registrarse aquí antes de que el registro exista.
constinit cvar_registry program_cvars;

constexpr std::string_view assignment_format = "Se escribe --cvar nombre=valor";

template <typename... Args>
cvar_failure fail(cvar_error error, std::span<char> buffer, std::format_string<Args...> format,
                  Args &&...args) {
    const auto written = std::format_to_n(buffer.data(), static_cast<std::ptrdiff_t>(buffer.size()),
                                          format, std::forward<Args>(args)...);
    return {.m_error = error, .m_message = {buffer.data(), written.out}};
}

// Lee el texto entero: si sobra algo, como en "2,5", no es un número.
template <typename T> std::optional<T> parse(std::string_view text) {
    T value{};
    const char *begin = text.data();
    const char *end = begin + text.size();
    const auto [stopped, error] = std::from_chars(begin, end, value);
    if (error != std::errc{} || stopped != end) {
        return std::nullopt;
    }
    return value;
}

template <> std::optional<bool> parse<bool>(std::string_view text) {
    if (text == "true") {
        return true;
    }
    if (text == "false") {
        return false;
    }
    return std::nullopt;
}

template <cvar_value T>
std::optional<cvar_failure> set_value(editable_cvar<T> &target, std::string_view text,
                                      std::string_view expected, std::span<char> buffer) {
    const std::optional<T> value = parse<T>(text);
    if (!value) {
        return fail(cvar_error::wrong_type, buffer, "{}: \"{}\" no sirve, tiene que ser {}",
                    target.name(), text, expected);
    }
    if (!target.set(*value)) {
        return fail(cvar_error::out_of_range, buffer,
                    "{}: {} no sirve, tiene que estar entre {} y {}", target.name(), *value,
                    target.min(), target.max());
    }
    return std::nullopt;
}

} // namespace

cvar_registry &all_cvars() { return program_cvars; }

void cvar_registry::add(cvar_base &added) {
    // `link` es el puntero que va a apuntar a la nueva: m_first o el m_next de otra. Así, insertar
    // al principio no es un caso aparte.
    cvar_base **link = &m_first;
    while (*link != nullptr && (*link)->m_name < added.m_name) {
        link = &(*link)->m_next;
    }
    MZ_CHECK(*link == nullptr || (*link)->m_name != added.m_name,
             "CVar \"{}\": el nombre está repetido", added.m_name);
    added.m_next = *link;
    *link = &added;
}

cvar_base *cvar_registry::find(std::string_view name) const {
    for (cvar_base *each = m_first; each != nullptr; each = each->m_next) {
        if (each->m_name == name) {
            return each;
        }
    }
    return nullptr;
}

std::optional<cvar_failure> set_from_text(const cvar_registry &registry,
                                          std::string_view assignment, std::span<char> buffer) {
    const std::size_t equals = assignment.find('=');
    if (equals == std::string_view::npos) {
        return fail(cvar_error::missing_value, buffer, "A \"{}\" le falta el valor. {}", assignment,
                    assignment_format);
    }
    const std::string_view name = assignment.substr(0, equals);
    const std::string_view text = assignment.substr(equals + 1);
    cvar_base *found = registry.find(name);
    if (found == nullptr) {
        return fail(cvar_error::unknown_name, buffer, "No existe la CVar \"{}\"", name);
    }
    // El tipo dice qué clase es: solo editable_cvar deriva de cvar_base. Un tipo nuevo necesita su
    // case, porque lo demás se toma por un booleano.
    switch (found->type()) {
    case cvar_type::integer:
        return set_value(static_cast<editable_cvar<std::int32_t> &>(*found), text, "un entero",
                         buffer);
    case cvar_type::number:
        return set_value(static_cast<editable_cvar<float> &>(*found), text,
                         "un número, con punto para los decimales", buffer);
    default:
        return set_value(static_cast<editable_cvar<bool> &>(*found), text, "true o false", buffer);
    }
}

std::optional<cvar_failure> apply_cvar_arguments(const cvar_registry &registry,
                                                 std::span<const char *const> arguments,
                                                 std::span<char> buffer) {
    for (std::size_t i = 0; i < arguments.size(); i += 2) {
        const std::string_view option = arguments[i];
        if (option != "--cvar") {
            return fail(cvar_error::unknown_argument, buffer, "No existe la opción \"{}\". {}",
                        option, assignment_format);
        }
        if (i + 1 == arguments.size()) {
            return fail(cvar_error::missing_value, buffer, "A --cvar le falta lo que cambia. {}",
                        assignment_format);
        }
        if (std::optional<cvar_failure> failure =
                set_from_text(registry, arguments[i + 1], buffer)) {
            return failure;
        }
    }
    return std::nullopt;
}

} // namespace mz::core
