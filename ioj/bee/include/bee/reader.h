#pragma once

#include <ioj/strings.h>

#include <bee/error_or.h>
#include <bee/syntax_indices.h>

namespace bee {
[[nodiscard]] auto read_forms(Diagnostics& diagnostics,
                              ioj::Strings& strings,
                              Sources const& sources,
                              Tokens& tokens,
                              Forms& forms,
                              SourceFileId file) -> ErrorOr<FormSpan>;

}
