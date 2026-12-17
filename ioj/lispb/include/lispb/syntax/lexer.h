#pragma once

#include <lispb/error_or.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/token_range.h>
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
[[nodiscard]] auto
    lex(Diagnostics& diagnostics, Sources const& sources, Tokens& tokens, SourceFileId file)
        -> ErrorOr<TokenRange>;

}
