#pragma once

#include <ioj/index_span.h>

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>

namespace lispb {
[[nodiscard]] auto read_forms(Diagnostics& diagnostics,
                              Sources const& sources,
                              Tokens& tokens,
                              Forms& forms,
                              SourceFileId file) -> ErrorOr<ioj::IndexSpan>;

}
