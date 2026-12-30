#pragma once

#include <lispb/error_or.h>
#include <lispb/output_files.h>

#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp::detail {

auto format_generated(Diagnostics& diagnostics,
                      OutputFiles const& files,
                      std::string_view project_root) -> ErrorOr<std::vector<std::string>>;

}
