#pragma once

#include <lispb/error_or.h>
#include <lispb/handle_range.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_range.h>

#include <cstddef>
#include <vector>

namespace lispb {

class Strings;
class Parser {
  public:
    // Supply a complete lexer-produced range, including its final end token.
    Parser(
        Diagnostics& diagnostics, Strings& strings, Tokens& tokens, Forms& forms, TokenRange range);
    auto parse() -> ErrorOr<HandleRange>;

  private:
    auto form() -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Strings& strings_;
    Tokens& tokens_;
    Forms& forms_;

    TokenRange range_;
    std::size_t index_{};
    std::vector<FormId> children_;
};

}
