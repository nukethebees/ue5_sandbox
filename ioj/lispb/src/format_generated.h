#pragma once

#include <lispb/error_or.h>

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp::detail {

struct FormatInput {
    std::string_view content;
    std::filesystem::path destination;
};

auto format_generated(Diagnostics& diagnostics, std::span<FormatInput const> files)
    -> ErrorOr<std::vector<std::string>>;

}
