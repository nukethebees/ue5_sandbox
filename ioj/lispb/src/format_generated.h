#pragma once

#include <lispb/error_or.h>
#include <lispb/output_files.h>

#include <filesystem>
#include <string>
#include <vector>

namespace lispb::cpp::detail {

auto format_generated(Diagnostics& diagnostics,
                      OutputFiles const& files,
                      std::filesystem::path const& project_root)
    -> ErrorOr<std::vector<std::string>>;

}
