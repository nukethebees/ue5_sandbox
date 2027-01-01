#include "format_generated.h"

#include <bee/generator.h>
#include <bee/indices.h>
#include <bee/output_files.h>

namespace bee::cpp {

auto FileFormatter::format_files(OutputFiles& files, std::string_view project_root)
    -> DiagnosticId {
    return detail::format_generated(diagnostics, files, project_root);
}

} // namespace bee::cpp
