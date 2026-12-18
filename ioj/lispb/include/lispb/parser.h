#pragma once

#include <ioj/index_span.h>

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <vector>

namespace lispb {

class Strings;
class Parser {
  public:
    // Supply a complete lexer-produced range, including its final end token.
    Parser(Diagnostics& diagnostics,
           Strings& strings,
           Tokens& tokens,
           Forms& forms,
           ioj::IndexSpan range);
    auto parse() -> ErrorOr<ioj::IndexSpan>;

  private:
    auto form() -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    Strings& strings_;
    Tokens& tokens_;
    Forms& forms_;

    ioj::IndexSpan range_;
    std::size_t index_{};
    std::vector<FormId> children_;
};

}
