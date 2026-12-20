#pragma once

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <vector>

namespace lispb {

class Strings;
class Parser {
  public:
    // Supply a complete lexer-produced token span, including its final end token.
    Parser(Diagnostics& diagnostics,
           Strings& strings,
           Tokens& tokens,
           Forms& forms,
           TokenSpan token_span);
    auto parse() -> ErrorOr<FormSpan>;

  private:
    auto form() -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Strings& strings_;
    Tokens& tokens_;
    Forms& forms_;

    TokenSpan token_span_;
    std::size_t index_{};
    std::vector<FormId> children_;
};

}
