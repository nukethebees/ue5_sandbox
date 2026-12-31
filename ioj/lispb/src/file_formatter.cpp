#include "format_generated.h"

#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/output_files.h>

namespace lispb::cpp {

auto FileFormatter::format_files(OutputFiles& files, std::string_view project_root)
    -> DiagnosticId {
    return detail::format_generated(diagnostics, files, project_root);
}

} // namespace lispb::cpp
