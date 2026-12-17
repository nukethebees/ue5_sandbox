#include <lispb/syntax/forms.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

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

Forms::Forms() {
    clear();
}

void Forms::clear() {
    form_tokens_.assign(1, {});
    form_children_.assign(1, {});
    form_ends_.assign(1, 0);
    form_expansions_.assign(1, {});
    child_ids_.clear();
    file_forms_.clear();
}

auto Forms::count() const -> std::uint32_t {
    return static_cast<std::uint32_t>(form_tokens_.size());
}

auto Forms::add_leaf(Tokens const& tokens, TokenId const token, ExpansionId const expansion)
    -> FormId {
    auto const id{FormId{count()}};
    form_tokens_.push_back(token);
    form_children_.push_back({});
    form_ends_.push_back(tokens.span(token).end_offset);
    form_expansions_.push_back(expansion);
    return id;
}

auto Forms::add_list(Tokens const& tokens,
                     TokenId const token,
                     std::span<FormId const> const children,
                     SourceSpan const closing) -> FormId {
    assert(tokens.kind(token) == TokenKind::left_parenthesis);
    auto const child_range{range(children)};
    auto const id{add_leaf(tokens, token, closing.expansion)};
    form_children_[id.value] = child_range;
    form_ends_[id.value] = closing.end_offset;
    return id;
}

auto Forms::token(FormId const id) const -> TokenId {
    assert(id.value > 0 && id.value < form_tokens_.size());
    return form_tokens_[id.value];
}

auto Forms::token_span(Tokens const& tokens, FormId const id) const -> SourceSpan {
    auto result{tokens.span(token(id))};
    if (form_expansions_[id.value].value != 0) {
        result.expansion = form_expansions_[id.value];
    }
    return result;
}

auto Forms::span(Tokens const& tokens, FormId const id) const -> SourceSpan {
    auto result{token_span(tokens, id)};
    result.end_offset = form_ends_[id.value];
    return result;
}

auto Forms::closing_span(Tokens const& tokens, FormId const id) const -> SourceSpan {
    assert(is_list(tokens, id));
    auto result{span(tokens, id)};
    result.offset = result.end_offset - 1;
    return result;
}

auto Forms::head_symbol(Tokens const& tokens, FormId id) const -> StringId {
    auto const items{children(id)};
    return !items.empty() && is_bare(tokens, items.front())
             ? tokens.identifier(token(items.front()))
             : StringId{};
}

auto Forms::head(Strings const& strings, Tokens const& tokens, FormId id) const
    -> std::string_view {
    return strings.view(head_symbol(tokens, id));
}

auto Forms::is_list(Tokens const& tokens, FormId const id) const -> bool {
    return tokens.kind(token(id)) == TokenKind::left_parenthesis;
}

auto Forms::is_bare(Tokens const& tokens, FormId id) const -> bool {
    return tokens.kind(token(id)) == TokenKind::symbol;
}

auto Forms::head_keyword(Tokens const& tokens, FormId id) const -> std::optional<LanguageKeyword> {
    auto const ids{children(id)};
    if (!is_list(tokens, id) || ids.empty() || !is_bare(tokens, ids.front())) {
        return std::nullopt;
    }
    return tokens.keyword(token(ids.front()));
}

auto Forms::items(HandleRange const range) const -> std::span<FormId const> {
    return std::span{child_ids_}.subspan(range.offset, range.count);
}

auto Forms::children(FormId const id) const -> std::span<FormId const> {
    return items(form_children_[id.value]);
}

auto Forms::child(FormId const id, std::size_t const index) const -> FormId {
    return children(id)[index];
}

auto Forms::range(std::span<FormId const> const ids) -> HandleRange {
    assert(child_ids_.size() + ids.size() <= std::numeric_limits<std::uint32_t>::max());
    auto const range{HandleRange{static_cast<std::uint32_t>(child_ids_.size()),
                                 static_cast<std::uint32_t>(ids.size())}};
    child_ids_.insert(child_ids_.end(), ids.begin(), ids.end());
    return range;
}

auto Forms::cached_forms(SourceFileId const file) const -> std::optional<HandleRange> {
    if (file.value < file_forms_.size() && file_forms_[file.value].has_value()) {
        return file_forms_[file.value];
    }
    return std::nullopt;
}

void Forms::cache_forms(SourceFileId const file, HandleRange const forms) {
    if (file_forms_.size() <= file.value) {
        file_forms_.resize(static_cast<std::size_t>(file.value) + 1);
    }
    file_forms_[file.value] = forms;
}

auto Forms::keyword(Diagnostics& diagnostics,
                    Sources const& sources,
                    Tokens const& tokens,
                    FormId const id,
                    std::string_view const purpose,
                    bool (*allowed)(LanguageKeyword) noexcept) const -> ErrorOr<LanguageKeyword> {
    using Result = ErrorOr<LanguageKeyword>;

    auto spelling_result{text(diagnostics, sources, tokens, id, purpose)};
    if (!spelling_result) {
        return ioj::err<Result>(spelling_result.error());
    }
    auto const spelling{*spelling_result};
    if (auto const value{tokens.keyword(token(id))}; value && allowed(*value)) {
        return ioj::ok<Result>(*value);
    }
    return ioj::err<Result>(
        diagnostics.add<DiagnosticKind::unknown>(token_span(tokens, id), purpose, spelling));
}

auto Forms::text(Diagnostics& diagnostics,
                 Sources const& sources,
                 Tokens const& tokens,
                 FormId form,
                 std::string_view purpose) const -> ErrorOr<std::string_view> {
    using Result = ErrorOr<std::string_view>;

    auto const id{token(form)};
    auto const kind{tokens.kind(id)};
    if (kind != TokenKind::symbol && kind != TokenKind::string) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::must_be_text_or_a_symbol>(
            token_span(tokens, form), purpose));
    }
    return ioj::ok<Result>(tokens.text(sources.strings(), id));
}

auto Forms::text_id(Diagnostics& diagnostics,
                    Sources const& sources,
                    Tokens const& tokens,
                    FormId form,
                    std::string_view purpose) const -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;

    auto text_result{text(diagnostics, sources, tokens, form, purpose)};
    if (!text_result) {
        return ioj::err<Result>(text_result.error());
    }
    static_cast<void>(*text_result);
    return ioj::ok<Result>(tokens.text_id(token(form)));
}

auto Forms::identifier(Diagnostics& diagnostics,
                       Sources const& sources,
                       Tokens const& tokens,
                       FormId form,
                       std::string_view purpose) const -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;

    auto value_result{text_id(diagnostics, sources, tokens, form, purpose)};
    if (!value_result) {
        return ioj::err<Result>(value_result.error());
    }
    auto const value{*value_result};
    if (is_bare(tokens, form)) {
        return ioj::ok<Result>(value);
    }
    if (tokens.spelling(token(form)).generated_name()) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::reserved_gensym_prefix>(token_span(tokens, form)));
    }
    return ioj::ok<Result>(sources.strings().intern(value));
}

}
