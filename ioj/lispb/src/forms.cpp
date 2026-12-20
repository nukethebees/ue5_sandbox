#include <lispb/forms.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/source_span.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace lispb {

auto Forms::count() const -> std::uint32_t {
    return static_cast<std::uint32_t>(form_tokens_.size());
}

auto Forms::add_form(TokenId const token,
                     FormKind const kind,
                     FormSpan const children,
                     std::uint32_t const end_offset,
                     ExpansionId const expansion) -> FormId {
    auto const id{FormId{count(), kind}};
    form_tokens_.push_back(token);
    form_child_spans_.push_back(children);
    form_end_offsets_.push_back(end_offset);
    form_expansions_.push_back(expansion);

    return id;
}

auto Forms::add_leaf(Tokens const& tokens,
                     TokenId const token,
                     FormKind const kind,
                     ExpansionId const expansion) -> FormId {
    return add_form(token, kind, {}, tokens.span(token).end_offset, expansion);
}

auto Forms::add_list(Tokens const& tokens,
                     TokenId const token,
                     std::span<FormId const> const children,
                     SourceSpan const closing) -> FormId {
    assert(tokens.kind(token) == TokenKind::LeftParenthesis);

    return add_form(
        token, FormKind::List, append_ids(children), closing.end_offset, closing.expansion);
}

auto Forms::token(FormId const id) const -> TokenId {
    assert(id.index() < form_tokens_.size());
    return form_tokens_[id.index()];
}

auto Forms::token_span(Tokens const& tokens, FormId const id) const -> SourceSpan {
    auto result{tokens.span(token(id))};
    if (auto const expansion{form_expansions_[id.index()]}; expansion != ExpansionId{}) {
        result.expansion = expansion;
    }

    return result;
}

auto Forms::span(Tokens const& tokens, FormId const id) const -> SourceSpan {
    auto result{token_span(tokens, id)};
    result.end_offset = form_end_offsets_[id.index()];

    return result;
}

auto Forms::closing_span(Tokens const& tokens, FormId const id) const -> SourceSpan {
    assert(is_list(tokens, id));

    auto result{span(tokens, id)};
    result.offset = result.end_offset - 1;

    return result;
}

auto Forms::head_symbol(Tokens const& tokens, FormId id) const -> StringId {
    auto const child_ids{children(id)};
    return !child_ids.empty() && is_bare(tokens, child_ids.front())
             ? tokens.identifier(token(child_ids.front()))
             : StringId{};
}

auto Forms::head(Strings const& strings, Tokens const& tokens, FormId id) const
    -> std::string_view {
    return strings.view(head_symbol(tokens, id));
}

auto Forms::is_list(Tokens const& tokens, FormId const id) const -> bool {
    return tokens.kind(token(id)) == TokenKind::LeftParenthesis;
}

auto Forms::is_bare(Tokens const& tokens, FormId id) const -> bool {
    return tokens.kind(token(id)) == TokenKind::Symbol;
}

auto Forms::head_keyword(Tokens const& tokens, FormId id) const -> std::optional<LanguageKeyword> {
    auto const child_ids{children(id)};
    if (!is_list(tokens, id) || child_ids.empty() || !is_bare(tokens, child_ids.front())) {
        return std::nullopt;
    }

    return tokens.keyword(token(child_ids.front()));
}

auto Forms::ids(FormSpan const span) const -> std::span<FormId const> {
    return std::span{form_ids_}.subspan(span.offset, span.count);
}

auto Forms::children(FormId const id) const -> std::span<FormId const> {
    return ids(form_child_spans_[id.index()]);
}

auto Forms::child(FormId const id, std::size_t const index) const -> FormId {
    return children(id)[index];
}

auto Forms::append_ids(std::span<FormId const> const ids) -> FormSpan {
    assert(form_ids_.size() + ids.size() <= std::numeric_limits<std::uint32_t>::max());

    auto const span{FormSpan{static_cast<std::uint32_t>(form_ids_.size()),
                             static_cast<std::uint32_t>(ids.size())}};
    form_ids_.insert(form_ids_.end(), ids.begin(), ids.end());

    return span;
}

auto Forms::keyword(Diagnostics& diagnostics,
                    Sources const& sources,
                    Tokens const& tokens,
                    FormId const id,
                    std::string_view const diagnostic_label,
                    bool (*allowed)(LanguageKeyword) noexcept) const -> ErrorOr<LanguageKeyword> {
    using Result = ErrorOr<LanguageKeyword>;

    auto spelling_result{text(diagnostics, sources, tokens, id, diagnostic_label)};
    RETURN_IF_ERROR(spelling_result);
    auto const spelling{*spelling_result};

    if (auto const value{tokens.keyword(token(id))}; value && allowed(*value)) {
        return ok<Result>(*value);
    }

    return err<Result>(diagnostics.add<DiagnosticKind::UnknownKeyword>(
        token_span(tokens, id), diagnostic_label, spelling));
}

auto Forms::text(Diagnostics& diagnostics,
                 Sources const& sources,
                 Tokens const& tokens,
                 FormId form,
                 std::string_view diagnostic_label) const -> ErrorOr<std::string_view> {
    using Result = ErrorOr<std::string_view>;

    auto id{text_id(diagnostics, sources, tokens, form, diagnostic_label)};
    RETURN_IF_ERROR(id);

    return ok<Result>(sources.strings().view(*id));
}

auto Forms::text_id(Diagnostics& diagnostics,
                    Sources const&,
                    Tokens const& tokens,
                    FormId form,
                    std::string_view diagnostic_label) const -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;

    auto const id{token(form)};
    auto const kind{tokens.kind(id)};
    if (kind != TokenKind::Symbol && kind != TokenKind::String) {
        return err<Result>(diagnostics.add<DiagnosticKind::MustBeTextOrASymbol>(
            token_span(tokens, form), diagnostic_label));
    }

    return ok<Result>(tokens.text_id(id));
}

auto Forms::identifier(Diagnostics& diagnostics,
                       Sources const& sources,
                       Tokens const& tokens,
                       FormId form,
                       std::string_view diagnostic_label) const -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;

    auto value_result{text_id(diagnostics, sources, tokens, form, diagnostic_label)};
    RETURN_IF_ERROR(value_result);
    auto const value{*value_result};

    if (!tokens.spelling(token(form)).logical_identifier()) {
        return err<Result>(diagnostics.add<DiagnosticKind::InvalidLogicalIdentifier>(
            token_span(tokens, form), sources.strings().view(value)));
    }

    return ok<Result>(value);
}

}
