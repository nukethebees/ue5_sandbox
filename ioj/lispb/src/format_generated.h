#pragma once

#include <ioj/virtual_array.h>

#include <lispb/error_or.h>
#include <lispb/output_files.h>

#include <string>
#include <string_view>

namespace lispb::cpp::detail {

auto format_generated(Diagnostics& diagnostics,
                      OutputFiles const& files,
                      std::string_view project_root) -> ErrorOr<ioj::VirtualArray<std::string>>;

}
