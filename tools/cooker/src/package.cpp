#include "mz/cooker/package.h"

#include "mz/cooker/file.h"
#include "mz/core/package_format.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

namespace mz::cooker {
namespace {

std::optional<std::vector<std::byte>> read_file(const std::string &path) {
    std::FILE *file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        return std::nullopt;
    }
    std::vector<std::byte> bytes;
    std::array<std::byte, std::size_t{64} << 10U> chunk{};
    std::size_t count = 0;
    while ((count = std::fread(chunk.data(), 1, chunk.size(), file)) > 0) {
        const auto read = std::span{chunk}.first(count);
        bytes.insert(bytes.end(), read.begin(), read.end());
    }
    // fread da 0 tanto al final del archivo como al fallar.
    const bool complete = std::ferror(file) == 0;
    static_cast<void>(std::fclose(file));
    return complete ? std::optional{std::move(bytes)} : std::nullopt;
}

} // namespace

core::result<std::monostate, cook_error> pack_files(const std::string &output,
                                                    const std::string &folder,
                                                    std::span<const std::string_view> names) {
    std::vector<std::vector<std::byte>> files;
    std::vector<core::package_input> inputs;
    files.reserve(names.size());
    for (const std::string_view name : names) {
        const std::string path = folder + "/" + std::string{name};
        std::optional<std::vector<std::byte>> bytes = read_file(path);
        if (!bytes.has_value()) {
            return core::unexpected{
                cook_error{.m_kind = cook_error_kind::cannot_read_resource, .m_object = path}};
        }
        files.push_back(std::move(*bytes));
        inputs.push_back({.m_name = name, .m_bytes = files.back()});
    }
    std::vector<std::byte> package(core::package_size(inputs));
    core::write_package(package, inputs);
    return write_file_atomic(output, package);
}

} // namespace mz::cooker
