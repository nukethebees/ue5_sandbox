#pragma once

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>

namespace lispb {
[[nodiscard]] auto read_forms(Diagnostics& diagnostics,
                              Strings& strings,
                              Sources const& sources,
                              Tokens& tokens,
                              Forms& forms,
                              SourceFileId file) -> ErrorOr<FormSpan>;

}
