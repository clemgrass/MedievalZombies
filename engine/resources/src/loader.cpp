#include "mz/resources/loader.h"

#include "mz/core/assert.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <utility>

namespace mz::resources {

using core::arena;
using core::asset_view;
using core::result;
using core::unexpected;
using platform::file;
using platform::file_error;

namespace {

using bytes_or_error = result<std::span<const std::byte>, file_error>;

// Lee un tramo del archivo a la arena, alineado como pide read_asset.
bytes_or_error read_range(const file &source, std::uint64_t offset, std::uint64_t size,
                          arena &memory) {
    const std::span<std::byte> bytes{memory.allocate(size, core::asset_section_alignment), size};
    const file_error error = platform::read_file_at(source, offset, bytes);
    if (error != file_error::none) {
        return unexpected{error};
    }
    return std::span<const std::byte>{bytes};
}

} // namespace

loader::loader(std::string_view folder) : m_folder(folder) {
    MZ_CHECK(folder.size() <= max_folder_size,
             "la ruta de la carpeta de recursos mide {} bytes (el máximo es {})", folder.size(),
             max_folder_size);
}

loader::loader(loader &&other) noexcept
    : m_folder(other.m_folder), m_package(std::exchange(other.m_package, std::nullopt)) {}

loader::~loader() {
    if (m_package.has_value()) {
        platform::close_file(m_package->m_file);
    }
}

result<asset_view, load_error> loader::load(std::string_view name, arena &memory) const {
    MZ_CHECK(core::is_resource_name(name), "\"{}\" no es un nombre de recurso (de 1 a {} bytes)",
             name, core::resource_name_size - 1);

    const arena::marker before = memory.mark();
    const bytes_or_error bytes = m_package.has_value() ? read_packed(*m_package, name, memory)
                                                       : read_loose(m_folder, name, memory);
    if (!bytes) {
        memory.rewind(before);
        return unexpected{load_error{bytes.error()}};
    }
    const auto asset = core::read_asset(bytes.value());
    if (!asset) {
        memory.rewind(before);
        return unexpected{load_error{asset.error()}};
    }
    return asset.value();
}

result<loader::package, load_error> loader::open(const char *path, arena &table_memory) {
    const file source = platform::open_file(path);
    if (source.m_error != file_error::none) {
        return unexpected{load_error{source.m_error}};
    }
    // Todavía no se sabe cuántas entradas hay, así que se lee lo más que puede ocupar la tabla:
    // una lectura de 16 KB en vez de dos más chicas.
    const arena::marker before = table_memory.mark();
    const std::uint64_t head_size =
        std::min<std::uint64_t>(source.m_size, core::package_max_table_size);
    const bytes_or_error head = read_range(source, 0, head_size, table_memory);
    if (!head) {
        table_memory.rewind(before);
        platform::close_file(source);
        return unexpected{load_error{head.error()}};
    }
    const auto table = core::read_package(head.value(), source.m_size);
    if (!table) {
        table_memory.rewind(before);
        platform::close_file(source);
        return unexpected{load_error{table.error()}};
    }
    return package{.m_file = source, .m_table = table.value()};
}

loader::bytes_or_error loader::read_loose(std::string_view folder, std::string_view name,
                                          arena &memory) {
    // La carpeta, la barra, el nombre y el '\0' que pide el sistema operativo. El constructor y
    // load() ya revisaron los dos largos, así que siempre cabe.
    std::array<char, max_folder_size + 1 + core::resource_name_size> path{};
    std::format_to_n(path.begin(), path.size() - 1, "{}/{}", folder, name);

    const file source = platform::open_file(path.data());
    if (source.m_error != file_error::none) {
        return unexpected{source.m_error};
    }
    const bytes_or_error bytes = read_range(source, 0, source.m_size, memory);
    platform::close_file(source);
    return bytes;
}

loader::bytes_or_error loader::read_packed(const package &source, std::string_view name,
                                           arena &memory) {
    const std::optional<core::package_entry> entry = source.m_table.find(name);
    if (!entry.has_value()) {
        return unexpected{file_error::not_found};
    }
    return read_range(source.m_file, entry->m_offset, entry->m_size, memory);
}

} // namespace mz::resources
