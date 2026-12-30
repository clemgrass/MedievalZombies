#include "mz/core/package_format.h"

#include "mz/core/assert.h"
#include "raw_bytes.h"

#include <algorithm>

namespace mz::core {

using detail::load;
using detail::store;
using detail::store_bytes;

namespace {

constexpr std::size_t entry_offset(std::size_t index) {
    return sizeof(package_header) + (index * sizeof(package_entry));
}

// Busca un nombre en las primeras `count` entradas de la tabla.
std::optional<package_entry> find_entry(std::span<const std::byte> head, std::size_t count,
                                        std::string_view name) {
    for (std::size_t i = 0; i < count; ++i) {
        const auto entry = load<package_entry>(head, entry_offset(i));
        if (entry.name() == name) {
            return entry;
        }
    }
    return std::nullopt;
}

} // namespace

namespace detail {

// El único que puede crear un package_view (ver el header).
struct package_reader {
    static package_view make(std::span<const std::byte> head, std::size_t entry_count) {
        return {head, entry_count};
    }
};

} // namespace detail

// Sin ningún '\0', el nombre ocupa el campo entero, y is_resource_name lo rechaza por largo.
std::string_view package_entry::name() const {
    const auto *const end = std::ranges::find(m_name, '\0');
    return {m_name.begin(), end};
}

bool is_resource_name(std::string_view name) {
    return !name.empty() && name.size() < resource_name_size &&
           name.find('\0') == std::string_view::npos;
}

package_entry package_view::entry(std::size_t index) const {
    MZ_CHECK(index < m_entry_count, "entrada {} de un paquete con {}", index, m_entry_count);
    return load<package_entry>(m_head, entry_offset(index));
}

std::optional<package_entry> package_view::find(std::string_view name) const {
    return find_entry(m_head, m_entry_count, name);
}

result<package_view, package_error> read_package(std::span<const std::byte> head,
                                                 std::uint64_t package_size) {
    const std::uint64_t head_size = std::min<std::uint64_t>(package_size, package_max_table_size);
    MZ_CHECK(head.size() == head_size, "el inicio del paquete mide {} bytes y tiene que medir {}",
             head.size(), head_size);

    if (head.size() < sizeof(package_header)) {
        return unexpected{package_error::too_small};
    }
    const auto header = load<package_header>(head, 0);
    if (header.m_signature != package_signature) {
        return unexpected{package_error::bad_signature};
    }
    if (header.m_format_version != package_format_version) {
        return unexpected{package_error::bad_version};
    }
    if (header.m_total_size != package_size) {
        return unexpected{package_error::size_mismatch};
    }

    // Primero la cuenta: con 2^58 entradas, el tamaño de la tabla daría la vuelta en 64 bits.
    if (header.m_entry_count > package_max_entries ||
        entry_offset(header.m_entry_count) > package_size) {
        return unexpected{package_error::table_out_of_bounds};
    }

    std::uint64_t previous_end = entry_offset(header.m_entry_count);
    for (std::size_t i = 0; i < header.m_entry_count; ++i) {
        const auto entry = load<package_entry>(head, entry_offset(i));
        if (!is_resource_name(entry.name())) {
            return unexpected{package_error::bad_name};
        }
        // Restar no desborda, porque primero se sabe que offset <= package_size.
        if (entry.m_offset > package_size || entry.m_size > package_size - entry.m_offset) {
            return unexpected{package_error::entry_out_of_bounds};
        }
        if (entry.m_offset < previous_end) {
            return unexpected{package_error::entries_out_of_order};
        }
        // Cada nombre contra los anteriores, O(n²): con 256 entradas son 32 640 comparaciones,
        // una sola vez, al abrir el paquete.
        if (find_entry(head, i, entry.name()).has_value()) {
            return unexpected{package_error::repeated_name};
        }
        previous_end = entry.m_offset + entry.m_size;
    }
    return detail::package_reader::make(head, header.m_entry_count);
}

std::size_t package_size(std::span<const package_input> inputs) {
    std::size_t size = entry_offset(inputs.size());
    for (const package_input &input : inputs) {
        size += input.m_bytes.size();
    }
    return size;
}

void write_package(std::span<std::byte> out, std::span<const package_input> inputs) {
    MZ_CHECK(inputs.size() <= package_max_entries, "un paquete con {} recursos (el máximo es {})",
             inputs.size(), package_max_entries);
    const std::size_t size = package_size(inputs);
    MZ_CHECK(out.size() == size, "el búfer de salida mide {} bytes y el paquete {}", out.size(),
             size);

    store(out, 0,
          package_header{
              .m_signature = package_signature,
              .m_format_version = package_format_version,
              .m_total_size = size,
              .m_entry_count = inputs.size(),
          });
    std::size_t offset = entry_offset(inputs.size());
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        const package_input &input = inputs[i];
        MZ_CHECK(is_resource_name(input.m_name),
                 "\"{}\" no es un nombre de recurso (de 1 a {} "
                 "bytes)",
                 input.m_name, resource_name_size - 1);
        MZ_CHECK(!find_entry(out, i, input.m_name).has_value(), "el recurso \"{}\" está dos veces",
                 input.m_name);
        // m_name empieza en cero: lo que sobra del campo queda definido, y los mismos recursos
        // dan siempre los mismos bytes.
        package_entry entry{.m_name = {}, .m_offset = offset, .m_size = input.m_bytes.size()};
        std::ranges::copy(input.m_name, entry.m_name.begin());
        store(out, entry_offset(i), entry);
        store_bytes(out, offset, input.m_bytes);
        offset += input.m_bytes.size();
    }
}

} // namespace mz::core
