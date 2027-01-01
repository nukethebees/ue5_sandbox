#pragma once

#include <ioj/frame_array.h>
#include <ioj/strings.h>

#include <bee/error_or.h>
#include <bee/syntax_indices.h>

#include <cstddef>

namespace bee {

class Parser {
  public:
    // Supply a complete lexer-produced token span, including its final end token.
    Parser(Diagnostics& diagnostics,
           ioj::Strings& strings,
           Tokens& tokens,
           Forms& forms,
           TokenSpan token_span);
    auto parse() -> ErrorOr<FormSpan>;

  private:
    auto form() -> ErrorOr<FormId>;

    Diagnostics& diagnostics_;
    ioj::Strings& strings_;
    Tokens& tokens_;
    Forms& forms_;

    TokenSpan token_span_;
    std::size_t index_{};
    ioj::FrameArray<FormId> children_;
};

}
