#pragma once

#include <ioj/string_id.h>

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>

namespace lispb {
[[nodiscard]] auto read_forms(Diagnostics& diagnostics,
                              ioj::Strings& strings,
                              Sources const& sources,
                              Tokens& tokens,
                              Forms& forms,
                              SourceFileId file) -> ErrorOr<FormSpan>;

}
