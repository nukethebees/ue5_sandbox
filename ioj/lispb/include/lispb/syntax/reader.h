#pragma once

#include <lispb/error_or.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>

namespace lispb {
[[nodiscard]] auto read_forms(Diagnostics& diagnostics,
                              Sources const& sources,
                              Tokens& tokens,
                              Forms& forms,
                              SourceFileId file) -> ErrorOr<HandleRange>;

}
