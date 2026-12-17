#include <lispb/syntax/parser.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <span>
#include <utility>

namespace lispb {

Parser::Parser(
    Diagnostics& diagnostics, Strings& strings, Tokens& tokens, Forms& forms, TokenRange range)
    : diagnostics_{diagnostics}
    , strings_{strings}
    , tokens_{tokens}
    , forms_{forms}
    , range_{range} {}

auto Parser::parse() -> ErrorOr<HandleRange> {
    using Result = ErrorOr<HandleRange>;

    std::vector<FormId> roots;
    while (tokens_.kind(TokenId{range_.offset + static_cast<std::uint32_t>(index_)}) !=
           TokenKind::end) {
        auto form_result{form()};
        if (!form_result) {
            return ioj::err<Result>(form_result.error());
        }
        roots.push_back(*form_result);
    }
    return ioj::ok<Result>(forms_.range(roots));
}
auto Parser::form() -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    assert(index_ < range_.count);
    auto const token{TokenId{range_.offset + static_cast<std::uint32_t>(index_++)}};
    auto const kind{tokens_.kind(token)};

    if (kind == TokenKind::right_parenthesis || kind == TokenKind::end) {
        return ioj::err<Result>(
            diagnostics_.add<DiagnosticKind::expected_expression>(tokens_.span(token)));
    }

    if (kind == TokenKind::prefix) {
        auto const span{tokens_.span(token)};
        auto const text{tokens_.text_id(token)};
        auto const next{TokenId{range_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens_.kind(next)};
        if (next_kind == TokenKind::end || next_kind == TokenKind::right_parenthesis) {
            return ioj::err<Result>(
                diagnostics_.add<DiagnosticKind::reader_prefix_requires_an_operand>(span));
        }

        auto operand_result{form()};
        if (!operand_result) {
            return ioj::err<Result>(operand_result.error());
        }
        auto const operand{*operand_result};

        auto const head{forms_.add_leaf(
            tokens_,
            tokens_.add(strings_, TokenKind::symbol, text, span, {}, tokens_.payload(token)))};
        return ioj::ok<Result>(
            forms_.add_list(tokens_,
                            tokens_.add(strings_, TokenKind::left_parenthesis, text, span),
                            std::array{head, operand},
                            forms_.span(tokens_, operand)));
    }

    if (kind != TokenKind::left_parenthesis) {
        return ioj::ok<Result>(forms_.add_leaf(tokens_, token));
    }

    auto const child_begin{children_.size()};
    while (index_ < range_.count) {
        auto const next{TokenId{range_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens_.kind(next)};
        if (next_kind == TokenKind::right_parenthesis) {
            ++index_;
            auto const result{forms_.add_list(
                tokens_, token, std::span{children_}.subspan(child_begin), tokens_.span(next))};
            children_.resize(child_begin);
            return ioj::ok<Result>(result);
        }
        if (next_kind == TokenKind::end) {
            break;
        }
        auto child_result{form()};
        if (!child_result) {
            return ioj::err<Result>(child_result.error());
        }
        auto const child{*child_result};
        children_.push_back(child);
    }
    return ioj::err<Result>(
        diagnostics_.add<DiagnosticKind::expected_closing_parenthesis>(tokens_.span(token)));
}

}
