#pragma once

#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/token_range.h>

#include <cstddef>
#include <vector>

namespace lispb {

class Parser {
  public:
    // Supply a complete lexer-produced range, including its final end token.
    explicit Parser(TokenRange range);
    auto parse(Sources& sources, Tokens& tokens, Forms& forms) -> HandleRange;
  private:
    auto form(Sources& sources, Tokens& tokens, Forms& forms) -> FormId;
    TokenRange range_;
    std::size_t index_{};
    std::vector<FormId> children_;
};

}
