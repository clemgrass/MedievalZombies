#pragma once

// state_hasher: mezcla valores en un hash de 64 bits, el de state_hash.h. La función de cada
// componente (hash_fields) le pasa sus campos, uno por uno.
//
//   state_hasher h;
//   h.mix(position);
//   h.mix(health);
//   h.value();
//
// Por qué campo por campo y no los bytes del struct de una vez: entre los campos puede haber
// relleno, y nadie le da un valor. Dos componentes iguales darían hashes distintos. Por eso mix()
// solo acepta los tipos de abajo; un struct o un puntero no compilan. Un puntero, además, cambia
// en cada ejecución.
//
// La función es FNV-1a: por cada byte, un xor y una multiplicación.
//
// - Las dos operaciones se pueden deshacer (el primo es impar), así que dos estados que difieren
//   en un solo byte nunca terminan en el mismo hash. Si difieren en más, juntarse es posible y muy
//   improbable: 1 en 2^64.
// - Va de a un byte y no es la más rápida, pero se calcula cada muchos pasos.
//
// Referencia: https://datatracker.ietf.org/doc/html/rfc9923

#include "mz/core/assert.h"
#include "mz/core/handle.h"
#include "mz/core/quat.h"
#include "mz/core/vec.h"
#include "mz/core/zone.h"

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>

namespace mz::core {

class state_hasher {
public:
    // Un entero o un bool, del byte menos significativo al más significativo.
    template <std::integral T> constexpr void mix(T value) {
        MZ_TRACE_ONLY();
        // Un negativo se completa con unos hasta los 64 bits, y no importa: solo se mezclan sus
        // sizeof(T) bytes.
        // NOLINTNEXTLINE(bugprone-signed-char-misuse)
        const auto bits = static_cast<std::uint64_t>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            m_state = (m_state ^ ((bits >> (8U * i)) & 0xffU)) * prime;
        }
    }

    // Un float, por sus bits: 0 y −0 son distintos, porque la simulación puede seguir distinto
    // desde cada uno. Un NaN aborta en Debug: ya es un bug de la simulación, y sus bits dependen
    // de si la cuenta la hizo el compilador o la máquina.
    //
    // Es una plantilla para que nada se convierta a float al llamarla.
    template <std::same_as<float> T> constexpr void mix(T value) {
        MZ_TRACE_ONLY();
        const auto bits = std::bit_cast<std::uint32_t>(value);
        MZ_ASSERT((bits & 0x7fffffffU) <= 0x7f800000U, "un NaN en el estado de la simulación");
        mix(bits);
    }

    constexpr void mix(vec3 v) {
        mix(v.m_x);
        mix(v.m_y);
        mix(v.m_z);
    }
    constexpr void mix(quat q) {
        mix(q.m_x);
        mix(q.m_y);
        mix(q.m_z);
        mix(q.m_w);
    }
    template <typename T> constexpr void mix(handle<T> h) {
        mix(h.index());
        mix(h.generation());
    }

    [[nodiscard]] constexpr std::uint64_t value() const { return m_state; }

private:
    // Las dos constantes de FNV de 64 bits.
    static constexpr std::uint64_t offset_basis = 0xcbf29ce484222325U;
    static constexpr std::uint64_t prime = 0x100000001b3U;

    std::uint64_t m_state = offset_basis;
};

} // namespace mz::core
