#include <lispb/parser.h>

#include <ioj/frame_array.h>
#include <ioj/strings.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>

#include <array>
#include <cassert>
#include <cstdint>
#include <span>
#include <utility>

namespace lispb {
namespace {

auto leaf_kind(TokenKind const kind) -> FormKind {
    switch (kind) {
        case TokenKind::Symbol:
            return FormKind::Symbol;
        case TokenKind::Integer:
            return FormKind::Integer;
        case TokenKind::Float32:
            return FormKind::Float32;
        case TokenKind::Float64:
            return FormKind::Float64;
        case TokenKind::Boolean:
            return FormKind::Boolean;
        case TokenKind::String:
            return FormKind::String;
        case TokenKind::RawLiteral:
            return FormKind::RawLiteral;
        default:
            std::unreachable();
    }
}

}

Parser::Parser(Diagnostics& diagnostics,
               ioj::Strings& strings,
               Tokens& tokens,
               Forms& forms,
               TokenSpan token_span)
    : diagnostics_{diagnostics}
    , strings_{strings}
    , tokens_{tokens}
    , forms_{forms}
    , token_span_{token_span} {}

auto Parser::parse() -> ErrorOr<FormSpan> {
    using Result = ErrorOr<FormSpan>;

    ioj::FrameArray<FormId> roots;

    while (tokens_.kind(TokenId{token_span_.offset + static_cast<std::uint32_t>(index_)}) !=
           TokenKind::End) {
        auto form_result{form()};
        RETURN_IF_ERROR(form_result);
        roots.push_back(*form_result);
    }

    return ok<Result>(forms_.append_ids(roots.view()));
}

auto Parser::form() -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    assert(index_ < token_span_.count);

    auto const token{TokenId{token_span_.offset + static_cast<std::uint32_t>(index_++)}};
    auto const kind{tokens_.kind(token)};

    if (kind == TokenKind::RightParenthesis || kind == TokenKind::End) {
        return err<Result>(
            diagnostics_.add<DiagnosticKind::ExpectedExpression>(tokens_.span(token)));
    }

    if (kind == TokenKind::Prefix || kind == TokenKind::PropertyPrefix) {
        auto const span{tokens_.span(token)};
        auto const text{tokens_.text_id(token)};
        auto const next{TokenId{token_span_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens_.kind(next)};
        auto const missing{next_kind == TokenKind::End || next_kind == TokenKind::RightParenthesis};
        if (kind == TokenKind::PropertyPrefix &&
            (missing || next_kind == TokenKind::PropertyPrefix)) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::PropertyRequiresAValue>(span, text));
        }

        if (missing) {
            return err<Result>(
                diagnostics_.add<DiagnosticKind::ReaderPrefixRequiresAnOperand>(span));
        }

        auto operand_result{form()};
        RETURN_IF_ERROR(operand_result);
        auto const operand{*operand_result};

        auto const opening{tokens_.add(strings_, TokenKind::LeftParenthesis, text, span)};
        auto head{forms_.add_leaf(
            tokens_.add(strings_, TokenKind::Symbol, text, span, {}, tokens_.payload(token)),
            FormKind::Symbol)};
        if (kind == TokenKind::PropertyPrefix) {
            auto const quote{strings_.intern(to_serialized_string(LanguageKeyword::Quote))};
            auto const symbol{forms_.add_leaf(tokens_.add(strings_, TokenKind::Symbol, quote, span),
                                              FormKind::Symbol)};
            head = forms_.add_list(opening, std::array{symbol, head}, span);
        }

        return ok<Result>(
            forms_.add_list(opening, std::array{head, operand}, forms_.span(operand)));
    }

    if (kind != TokenKind::LeftParenthesis) {
        return ok<Result>(forms_.add_leaf(token, leaf_kind(kind)));
    }

    auto const child_begin{children_.size()};

    while (index_ < token_span_.count) {
        auto const next{TokenId{token_span_.offset + static_cast<std::uint32_t>(index_)}};
        auto const next_kind{tokens_.kind(next)};
        if (next_kind == TokenKind::RightParenthesis) {
            ++index_;
            auto const result{
                forms_.add_list(token, children_.view().subspan(child_begin), tokens_.span(next))};
            children_.resize(child_begin);

            return ok<Result>(result);
        }

        if (next_kind == TokenKind::End) {
            break;
        }

        auto child_result{form()};
        RETURN_IF_ERROR(child_result);
        auto const child{*child_result};
        children_.push_back(child);
    }

    return err<Result>(
        diagnostics_.add<DiagnosticKind::ExpectedClosingParenthesis>(tokens_.span(token)));
}

}
