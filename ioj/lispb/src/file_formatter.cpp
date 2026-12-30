#include "format_generated.h"

#include <lispb/error_or.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/output_files.h>

namespace lispb::cpp {

auto FileFormatter::format_files(OutputFiles& files, std::string_view project_root)
    -> DiagnosticId {
    using Result = DiagnosticId;

    ASSIGN_OR_RETURN(files.contents, detail::format_generated(diagnostics, files, project_root));
    return {};
}

} // namespace lispb::cpp
