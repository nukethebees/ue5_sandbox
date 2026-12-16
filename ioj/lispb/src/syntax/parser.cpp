#include <lispb/syntax/parser.h>

#include <lispb/diagnostics.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <span>

namespace lispb {

Parser::Parser(Syntax& syntax, TokenRange tokens)
    : syntax_{syntax}
    , tokens_{tokens} {}
auto Parser::parse() -> HandleRange {
    auto const& store{syntax_.tokens()};
    std::vector<FormId> roots;
    while (store.kind(TokenId{tokens_.offset + static_cast<std::uint32_t>(index_)}) !=
           TokenKind::end) {
        roots.push_back(form());
    }
    return syntax_.range(roots);
}
auto Parser::form() -> FormId {
    assert(index_ < tokens_.count);
    auto& store{syntax_.tokens()};
    auto const token{TokenId{tokens_.offset + static_cast<std::uint32_t>(index_++)}};
    auto const kind{store.kind(token)};
    auto& sources{syntax_.sources()};
    auto& diagnostics{sources.diagnostics()};

    if (kind == TokenKind::right_parenthesis || kind == TokenKind::end) {
        diagnostics.fail(sources, store.span(token), "expected an expression");
    }

    if (kind == TokenKind::prefix) {
        auto const span{store.span(token)};
        auto const text{store.text_id(token)};
        auto const next{TokenId{tokens_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{store.kind(next)};
        if (next_kind == TokenKind::end || next_kind == TokenKind::right_parenthesis) {
            diagnostics.fail(sources, span, "reader prefix requires an operand");
        }

        auto const operand{form()};
        auto& strings{syntax_.strings()};
        auto const head{syntax_.add_leaf(
            store.add(strings, TokenKind::symbol, text, span, {}, store.payload(token)))};
        return syntax_.add_list(store.add(strings, TokenKind::left_parenthesis, text, span),
                                std::array{head, operand},
                                syntax_.span(operand));
    }

    if (kind != TokenKind::left_parenthesis) {
        return syntax_.add_leaf(token);
    }

    auto const child_begin{children_.size()};
    while (index_ < tokens_.count) {
        auto const next{TokenId{tokens_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{store.kind(next)};
        if (next_kind == TokenKind::right_parenthesis) {
            ++index_;
            auto const result{syntax_.add_list(
                token, std::span{children_}.subspan(child_begin), store.span(next))};
            children_.resize(child_begin);
            return result;
        }
        if (next_kind == TokenKind::end) {
            break;
        }
        auto const child{form()};
        children_.push_back(child);
    }
    diagnostics.fail(sources, store.span(token), "expected ')' after expression");
}

}
