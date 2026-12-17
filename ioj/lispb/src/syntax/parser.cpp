#include <lispb/syntax/parser.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <span>
#include <utility>

namespace lispb {

Parser::Parser(TokenRange range)
    : range_{range} {}

auto Parser::parse(Diagnostics& diagnostics, Sources& sources, Tokens& tokens, Forms& forms)
    -> ErrorOr<HandleRange> {
    using Result = ErrorOr<HandleRange>;

    std::vector<FormId> roots;
    while (tokens.kind(TokenId{range_.offset + static_cast<std::uint32_t>(index_)}) !=
           TokenKind::end) {
        auto form_result{form(diagnostics, sources, tokens, forms)};
        if (!form_result) {
            return ioj::err<Result>(form_result.error());
        }
        roots.push_back(*form_result);
    }
    return ioj::ok<Result>(forms.range(roots));
}
auto Parser::form(Diagnostics& diagnostics, Sources& sources, Tokens& tokens, Forms& forms)
    -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    assert(index_ < range_.count);
    auto const token{TokenId{range_.offset + static_cast<std::uint32_t>(index_++)}};
    auto const kind{tokens.kind(token)};

    if (kind == TokenKind::right_parenthesis || kind == TokenKind::end) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::expected_expression>(tokens.span(token)));
    }

    if (kind == TokenKind::prefix) {
        auto const span{tokens.span(token)};
        auto const text{tokens.text_id(token)};
        auto const next{TokenId{range_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens.kind(next)};
        if (next_kind == TokenKind::end || next_kind == TokenKind::right_parenthesis) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::reader_prefix_requires_an_operand>(span));
        }

        auto operand_result{form(diagnostics, sources, tokens, forms)};
        if (!operand_result) {
            return ioj::err<Result>(operand_result.error());
        }
        auto const operand{*operand_result};
        auto& strings{sources.strings()};
        auto const head{forms.add_leaf(
            tokens, tokens.add(strings, TokenKind::symbol, text, span, {}, tokens.payload(token)))};
        return ioj::ok<Result>(
            forms.add_list(tokens,
                           tokens.add(strings, TokenKind::left_parenthesis, text, span),
                           std::array{head, operand},
                           forms.span(tokens, operand)));
    }

    if (kind != TokenKind::left_parenthesis) {
        return ioj::ok<Result>(forms.add_leaf(tokens, token));
    }

    auto const child_begin{children_.size()};
    while (index_ < range_.count) {
        auto const next{TokenId{range_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens.kind(next)};
        if (next_kind == TokenKind::right_parenthesis) {
            ++index_;
            auto const result{forms.add_list(
                tokens, token, std::span{children_}.subspan(child_begin), tokens.span(next))};
            children_.resize(child_begin);
            return ioj::ok<Result>(result);
        }
        if (next_kind == TokenKind::end) {
            break;
        }
        auto child_result{form(diagnostics, sources, tokens, forms)};
        if (!child_result) {
            return ioj::err<Result>(child_result.error());
        }
        auto const child{*child_result};
        children_.push_back(child);
    }
    return ioj::err<Result>(
        diagnostics.add<DiagnosticKind::expected_closing_parenthesis>(tokens.span(token)));
}

}
