#pragma once

// Leer las secciones de un asset cocinado en los tests.

#include "mz/core/asset_format.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>
#include <span>
#include <vector>

namespace mz::test {

// Una sección, copiada a un vector de sus structs (memcpy: los bytes no son objetos). Si el
// asset no la tiene, sale vacío.
template <typename T>
std::vector<T> section_as(const core::asset_view &asset, core::section_kind kind) {
    const auto found = asset.find(kind);
    const std::span<const std::byte> bytes =
        found.has_value() ? found->m_bytes : std::span<const std::byte>{};
    EXPECT_EQ(bytes.size() % sizeof(T), 0U);
    std::vector<T> values(bytes.size() / sizeof(T));
    if (!values.empty()) {
        std::memcpy(values.data(), bytes.data(), values.size() * sizeof(T));
    }
    return values;
}

} // namespace mz::test
