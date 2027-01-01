#pragma once

#include <bee/indices.h>
#include <bee/output_files.h>

#include <string_view>

namespace bee::cpp::detail {

auto format_generated(Diagnostics& diagnostics, OutputFiles& files, std::string_view project_root)
    -> DiagnosticId;

}
