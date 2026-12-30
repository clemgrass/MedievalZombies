#pragma once

// Las CVars: los valores que se ajustan jugando, sin recompilar. Cada una se declara en el módulo
// que la usa, y se lee como una variable:
//
//   MZ_CVAR cvar<float> orbit_radius{{.m_name = "game.orbit_radius",
//                                     .m_default = 3.0F,
//                                     .m_min = 1.0F,
//                                     .m_max = 3.5F,
//                                     .m_affects = cvar_affects::presentation,
//                                     .m_description = "Distancia al centro, en metros"}};
//
//   const float radius = orbit_radius.get();
//
// En los builds de desarrollo se cambian al arrancar: game --cvar game.orbit_radius=2
//
// En release cada CVar es una constante con su valor por defecto: no hay registro ni nombres, y
// nada de lo que está bajo MZ_CVARS existe. Un valor ajustado pasa a valer ahí cuando se copia a
// su m_default.
//
// Las opciones que elige el jugador (la sensibilidad, invertir un eje) no son CVars.

#include "mz/core/assert.h"

#include <concepts>
#include <cstdint>
#include <string_view>

#if MZ_CVARS
#include <optional>
#include <span>
#endif

namespace mz::core {

// Si cambiarla cambia lo que pasa en la partida o solo cómo se ve y se oye. Un replay tiene que
// aplicar los mismos cambios de las primeras en los mismos pasos, o termina en otra partida.
enum class cvar_affects : std::uint8_t { simulation, presentation };

template <typename T>
concept cvar_value =
    std::same_as<T, std::int32_t> || std::same_as<T, float> || std::same_as<T, bool>;

// Lo que declara una CVar. Ningún campo tiene un valor de partida: olvidar uno no compila.
// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init): a propósito, por lo de arriba.
template <cvar_value T> struct cvar_spec {
    // El sistema y el valor, en minúsculas: "camera.distance".
    std::string_view m_name;
    T m_default;
    T m_min;
    T m_max;
    cvar_affects m_affects;
    std::string_view m_description;
};

// Un booleano no declara límites.
template <> struct cvar_spec<bool> {
    std::string_view m_name;
    bool m_default;
    cvar_affects m_affects;
    std::string_view m_description;

    static constexpr bool m_min = false;
    static constexpr bool m_max = true;
};

namespace detail {

// Escrito así, NaN queda afuera: no es mayor ni menor que nada.
template <cvar_value T> [[nodiscard]] constexpr bool within(T value, T min, T max) {
    return value >= min && value <= max;
}

[[nodiscard]] constexpr bool valid_cvar_name(std::string_view name) {
    for (const char c : name) {
        const bool allowed =
            (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        if (!allowed) {
            return false;
        }
    }
    return !name.empty();
}

// En una constante de release corre al compilar, y ahí el error es que no compila.
template <cvar_value T> constexpr void check_spec(const cvar_spec<T> &spec) {
    MZ_CHECK(valid_cvar_name(spec.m_name),
             "nombre de CVar inválido: \"{}\". Lleva solo a-z, 0-9, _ y punto", spec.m_name);
    MZ_CHECK(within(spec.m_default, spec.m_min, spec.m_max),
             "CVar \"{}\": el valor por defecto está fuera de sus límites", spec.m_name);
}

} // namespace detail

#if MZ_CVARS

#define MZ_CVAR inline

enum class cvar_type : std::uint8_t { integer, number, boolean };

class cvar_registry;

// Lo que tienen en común las CVars de cualquier tipo. Es un nodo de la lista del registro: la
// memoria es la de la propia variable, así que registrar no pide nada, ni antes de main.
class cvar_base {
public:
    cvar_base(const cvar_base &) = delete;
    cvar_base &operator=(const cvar_base &) = delete;
    cvar_base(cvar_base &&) = delete;
    cvar_base &operator=(cvar_base &&) = delete;

    [[nodiscard]] std::string_view name() const { return m_name; }
    [[nodiscard]] std::string_view description() const { return m_description; }
    [[nodiscard]] cvar_type type() const { return m_type; }
    [[nodiscard]] cvar_affects affects() const { return m_affects; }
    // La que sigue por orden de nombre, o nullptr.
    [[nodiscard]] const cvar_base *next() const { return m_next; }

protected:
    cvar_base(std::string_view name, std::string_view description, cvar_type type,
              cvar_affects affects)
        : m_name(name), m_description(description), m_type(type), m_affects(affects) {}
    ~cvar_base() = default;

private:
    friend class cvar_registry;

    cvar_base *m_next = nullptr;
    std::string_view m_name;
    std::string_view m_description;
    cvar_type m_type;
    cvar_affects m_affects;
};

// Las CVars que existen, ordenadas por nombre. Se recorre al registrar y al buscar un nombre;
// leer una CVar no pasa por aquí.
class cvar_registry {
public:
    // Aborta si el nombre ya está. La CVar tiene que vivir tanto como el registro.
    void add(cvar_base &added);

    [[nodiscard]] cvar_base *find(std::string_view name) const;
    [[nodiscard]] const cvar_base *first() const { return m_first; }

private:
    cvar_base *m_first = nullptr;
};

// El registro del programa.
[[nodiscard]] cvar_registry &all_cvars();

template <cvar_value T> class editable_cvar : public cvar_base {
public:
    explicit editable_cvar(const cvar_spec<T> &spec, cvar_registry &registry = all_cvars())
        : cvar_base(spec.m_name, spec.m_description, type_of_value(), spec.m_affects),
          m_value(spec.m_default), m_min(spec.m_min), m_max(spec.m_max) {
        detail::check_spec(spec);
        registry.add(*this);
    }

    [[nodiscard]] T get() const { return m_value; }
    [[nodiscard]] T min() const { return m_min; }
    [[nodiscard]] T max() const { return m_max; }

    // Fuera de los límites no cambia nada, y da false.
    [[nodiscard]] bool set(T value) {
        if (!detail::within(value, m_min, m_max)) {
            return false;
        }
        m_value = value;
        return true;
    }

private:
    static constexpr cvar_type type_of_value() {
        if constexpr (std::same_as<T, bool>) {
            return cvar_type::boolean;
        } else if constexpr (std::same_as<T, float>) {
            return cvar_type::number;
        } else {
            return cvar_type::integer;
        }
    }

    T m_value;
    T m_min;
    T m_max;
};

template <cvar_value T> using cvar = editable_cvar<T>;

enum class cvar_error : std::uint8_t {
    missing_value,
    unknown_name,
    wrong_type,
    out_of_range,
    unknown_argument,
};

struct cvar_failure {
    cvar_error m_error;
    // Para mostrarlo tal cual. Está en el buffer del que llamó, cortado si no cabía.
    std::string_view m_message;
};

// Cambia una CVar con el texto "nombre=valor". Si no se puede, no cambia nada y dice por qué.
[[nodiscard]] std::optional<cvar_failure>
set_from_text(const cvar_registry &registry, std::string_view assignment, std::span<char> buffer);

// Aplica los argumentos del programa, sin su nombre: --cvar nombre=valor, las veces que haga
// falta. Se detiene en el primero que falla.
[[nodiscard]] std::optional<cvar_failure>
apply_cvar_arguments(const cvar_registry &registry, std::span<const char *const> arguments,
                     std::span<char> buffer);

#else

#define MZ_CVAR inline constexpr

// Se llama distinto que la editable porque un test usa las dos en el mismo programa.
template <cvar_value T> class constant_cvar {
public:
    // consteval: el nombre y los límites se usan al compilar y no llegan al binario.
    consteval explicit constant_cvar(const cvar_spec<T> &spec) : m_value(spec.m_default) {
        detail::check_spec(spec);
    }

    [[nodiscard]] constexpr T get() const { return m_value; }

private:
    T m_value;
};

template <cvar_value T> using cvar = constant_cvar<T>;

#endif

} // namespace mz::core
