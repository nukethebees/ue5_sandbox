#pragma once

#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/token_range.h>

#include <cstddef>
#include <vector>

namespace lispb {
class Syntax;

class SyntaxParser {
  public:
    // Supply a complete lexer-produced range, including its final end token.
    SyntaxParser(Syntax& syntax, TokenRange tokens);
    auto parse() -> HandleRange;
  private:
    auto form() -> FormId;
    Syntax& syntax_;
    TokenRange tokens_;
    std::size_t index_{};
    std::vector<FormId> children_;
};

}
