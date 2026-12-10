#include <lispb/syntax/source_error.h>

#include <lispb/diagnostics.h>

namespace lispb {

SourceError::SourceError(Diagnostics const& diagnostics,
                         Sources const& sources,
                         DiagnosticId diagnostic)
    : std::runtime_error{diagnostics.format(diagnostic, sources)}
    , diagnostic_{diagnostic} {}

}
