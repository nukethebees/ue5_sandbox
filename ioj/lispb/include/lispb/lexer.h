#pragma once

#include <ioj/string_id.h>

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>
#include <lispb/word_spelling.h>

#include <cstdint>
#include <string_view>

namespace lispb {
class Sources;
class Tokens;

struct WordClassification {
    WordSpelling spelling;
    std::uint32_t keyword_payload{};
};

[[nodiscard]] auto classify_word(std::string_view text) -> WordClassification;
[[nodiscard]] auto lex(Diagnostics& diagnostics,
                       ioj::Strings& strings,
                       Sources const& sources,
                       Tokens& tokens,
                       SourceFileId file) -> ErrorOr<TokenSpan>;

}
