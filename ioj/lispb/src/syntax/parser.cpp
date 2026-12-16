#include <lispb/syntax/parser.h>

#include <lispb/diagnostics.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <span>

namespace lispb {

Parser::Parser(TokenRange range)
    : range_{range} {}

auto Parser::parse(Sources& sources, Tokens& tokens, Forms& forms) -> HandleRange {
    std::vector<FormId> roots;
    while (tokens.kind(TokenId{range_.offset + static_cast<std::uint32_t>(index_)}) !=
           TokenKind::end) {
        roots.push_back(form(sources, tokens, forms));
    }
    return forms.range(roots);
}
auto Parser::form(Sources& sources, Tokens& tokens, Forms& forms) -> FormId {
    assert(index_ < range_.count);
    auto const token{TokenId{range_.offset + static_cast<std::uint32_t>(index_++)}};
    auto const kind{tokens.kind(token)};
    auto& diagnostics{sources.diagnostics()};

    if (kind == TokenKind::right_parenthesis || kind == TokenKind::end) {
        diagnostics.fail(sources, tokens.span(token), "expected an expression");
    }

    if (kind == TokenKind::prefix) {
        auto const span{tokens.span(token)};
        auto const text{tokens.text_id(token)};
        auto const next{TokenId{range_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens.kind(next)};
        if (next_kind == TokenKind::end || next_kind == TokenKind::right_parenthesis) {
            diagnostics.fail(sources, span, "reader prefix requires an operand");
        }

        auto const operand{form(sources, tokens, forms)};
        auto& strings{sources.strings()};
        auto const head{forms.add_leaf(
            tokens, tokens.add(strings, TokenKind::symbol, text, span, {}, tokens.payload(token)))};
        return forms.add_list(tokens,
                              tokens.add(strings, TokenKind::left_parenthesis, text, span),
                              std::array{head, operand},
                              forms.span(tokens, operand));
    }

    if (kind != TokenKind::left_parenthesis) {
        return forms.add_leaf(tokens, token);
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
            return result;
        }
        if (next_kind == TokenKind::end) {
            break;
        }
        auto const child{form(sources, tokens, forms)};
        children_.push_back(child);
    }
    diagnostics.fail(sources, tokens.span(token), "expected ')' after expression");
}

}
