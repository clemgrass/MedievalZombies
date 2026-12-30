#pragma once

// Leer y escribir los structs de los formatos en disco (asset_format, package_format) sobre un
// búfer de bytes.

#include <cstddef>
#include <cstring>
#include <span>
#include <type_traits>

namespace mz::core::detail {

// Los structs se copian a variables locales con memcpy, en vez de leerlos con un
// reinterpret_cast sobre el búfer. En C++20, tratar unos bytes como un struct que nunca se
// construyó ahí es terreno gris del modelo de objetos (C++23 lo resuelve con
// std::start_lifetime_as), y copiar unos bytes no cuesta nada: el compilador lo vuelve un par
// de cargas. memcpy solo copia bien un tipo trivialmente copiable: el requires lo exige.
template <typename T>
    requires std::is_trivially_copyable_v<T>
T load(std::span<const std::byte> bytes, std::size_t offset) {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    return value;
}

template <typename T>
    requires std::is_trivially_copyable_v<T>
void store(std::span<std::byte> out, std::size_t offset, const T &value) {
    std::memcpy(out.data() + offset, &value, sizeof(T));
}

// Copia un bloque de datos entero. Uno vacío puede venir con data() nulo, y memcpy con un
// puntero nulo es comportamiento indefinido aunque copie 0 bytes.
inline void store_bytes(std::span<std::byte> out, std::size_t offset,
                        std::span<const std::byte> bytes) {
    if (!bytes.empty()) {
        std::memcpy(out.data() + offset, bytes.data(), bytes.size());
    }
}

} // namespace mz::core::detail
