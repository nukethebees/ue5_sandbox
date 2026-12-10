#pragma once

#include <lispb/syntax/indices.h>
#include <lispb/syntax/token_range.h>
#include <lispb/word_spelling.h>

#include <string_view>

namespace lispb {
class Syntax;

[[nodiscard]] auto classify_name(std::string_view text) -> WordSpelling;
[[nodiscard]] auto lex(Syntax& syntax, SourceFileId file) -> TokenRange;

}
