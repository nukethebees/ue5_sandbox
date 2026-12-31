#pragma once

#include <lispb/indices.h>
#include <lispb/output_files.h>

#include <string_view>

namespace lispb::cpp::detail {

auto format_generated(Diagnostics& diagnostics, OutputFiles& files, std::string_view project_root)
    -> DiagnosticId;

}
