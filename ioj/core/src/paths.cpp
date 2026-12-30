#include <ioj/paths.h>

#include <ioj/require.h>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace ioj::paths {
namespace {
auto combine(std::string_view const left,
             std::string_view const right,
             bool const separate,
             FrameArray<char>& output) noexcept -> std::string_view {
    auto const extra{separate ? 2U : 1U};
    auto const limit{std::numeric_limits<std::uint32_t>::max() - extra};
    require(left.size() <= limit && right.size() <= limit - left.size(), "Path buffer too large");

    output.clear();
    output.resize_uninitialised(static_cast<std::uint32_t>(left.size() + right.size() + extra));
    auto* next{std::copy(left.begin(), left.end(), output.data())};
    if (separate) {
        *next++ = '\\';
    }

    *std::copy(right.begin(), right.end(), next) = '\0';
    return {output.data(), output.size() - 1U};
}
}

auto parent(std::string_view const path) noexcept -> std::string_view {
    auto const separator{path.find_last_of("/\\")};
    if (separator == std::string_view::npos) {
        return {};
    }

    auto const root_size{
        path.size() >= 3 && path[1] == ':' && (path[2] == '/' || path[2] == '\\') ? 3U : 1U};
    auto end{std::max<std::size_t>(root_size, separator)};
    while (end > root_size && (path[end - 1] == '/' || path[end - 1] == '\\')) {
        --end;
    }

    return path.substr(0, end);
}

auto filename(std::string_view const path) noexcept -> std::string_view {
    auto const separator{path.find_last_of("/\\")};
    return separator == std::string_view::npos ? path : path.substr(separator + 1);
}

auto join(std::string_view directory, std::string_view relative, FrameArray<char>& output) noexcept
    -> std::string_view {
    auto const last{directory.find_last_not_of("/\\")};
    if (last == std::string_view::npos) {
        directory = directory.substr(0, 1);
    } else {
        directory = directory.substr(0, last + 2);
    }

    while (relative.starts_with('/') || relative.starts_with('\\')) {
        relative.remove_prefix(1);
    }

    return combine(directory,
                   relative,
                   !directory.empty() && !directory.ends_with('/') && !directory.ends_with('\\'),
                   output);
}

auto concat(std::string_view const path,
            std::string_view const suffix,
            FrameArray<char>& output) noexcept -> std::string_view {
    return combine(path, suffix, false, output);
}
}
