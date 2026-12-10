#pragma once

#include <lispb/syntax/indices.h>
#include <lispb/syntax/token_range.h>

namespace lispb {
class Syntax;

[[nodiscard]] auto lex(Syntax& syntax, SourceFileId file) -> TokenRange;

}
