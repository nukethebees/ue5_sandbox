#include <lispb/syntax/syntax.h>

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>

namespace lispb {

Syntax::Syntax(lispb::Strings& strings, Sources& sources)
    : strings_{&strings}
    , sources_{&sources} {
    clear();
}

auto Syntax::kind(TokenId const id) const -> TokenKind {
    assert(id.value > 0 && id.value < token_kinds_.size());
    return token_kinds_[id.value];
}
auto Syntax::text_id(TokenId const id) const -> StringId {
    return token_texts_[id.value];
}
auto Syntax::identifier(TokenId const id) const -> StringId {
    auto const token_kind{kind(id)};
    return token_kind == TokenKind::symbol || token_kind == TokenKind::attribute ? text_id(id)
                                                                                 : StringId{};
}
auto Syntax::text(TokenId const id) const -> std::string_view {
    return strings_->view(text_id(id));
}
auto Syntax::tag(TokenId const id) const -> std::string_view {
    return strings_->view(token_tags_[id.value]);
}

auto Syntax::keyword(TokenId const id) const -> std::optional<LanguageKeyword> {
    switch (kind(id)) {
        case TokenKind::boolean:
            return token_payload(id) ? LanguageKeyword::true_ : LanguageKeyword::false_;
        case TokenKind::symbol:
        case TokenKind::attribute:
        case TokenKind::string:
        case TokenKind::prefix:
        case TokenKind::raw_literal: {
            auto const value{token_payload(id)};
            return value ? std::optional{static_cast<LanguageKeyword>(value - 1u)} : std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

auto Syntax::keyword(FormId const id,
                     std::string_view const purpose,
                     bool (*allowed)(LanguageKeyword) noexcept) const -> LanguageKeyword {
    auto const spelling{text(id, purpose)};
    if (auto const value{keyword(id)}; value && allowed(*value)) {
        return *value;
    }
    fail(id, std::format("unknown {} '{}'", purpose, spelling));
}
auto Syntax::token_span(TokenId const id) const -> SourceSpan {
    return token_spans_[id.value];
}
auto Syntax::token(FormId const id) const -> TokenId {
    assert(id.value > 0 && id.value < form_tokens_.size());
    return form_tokens_[id.value];
}
auto Syntax::kind(FormId const id) const -> TokenKind {
    return kind(token(id));
}
auto Syntax::text_id(FormId const id) const -> StringId {
    return text_id(token(id));
}
auto Syntax::identifier(FormId const id) const -> StringId {
    return identifier(token(id));
}
auto Syntax::text(FormId const id) const -> std::string_view {
    return text(token(id));
}
auto Syntax::tag(FormId const id) const -> std::string_view {
    return tag(token(id));
}
auto Syntax::token_span(FormId const id) const -> SourceSpan {
    auto result{token_span(token(id))};
    if (form_expansions_[id.value].value != 0) {
        result.expansion = form_expansions_[id.value];
    }
    return result;
}
auto Syntax::span(FormId const id) const -> SourceSpan {
    auto result{token_span(id)};
    result.end_offset = form_ends_[id.value];
    return result;
}
auto Syntax::closing_span(FormId const id) const -> SourceSpan {
    assert(is_list(id));
    auto result{span(id)};
    result.offset = result.end_offset - 1;
    return result;
}
auto Syntax::head_symbol(FormId id) const -> StringId {
    auto const items{children(id)};
    return !items.empty() && is_bare(items.front()) ? identifier(items.front()) : StringId{};
}
auto Syntax::head(FormId id) const -> std::string_view {
    return strings().view(head_symbol(id));
}
auto Syntax::is_list(FormId const id) const -> bool {
    return kind(id) == TokenKind::left_parenthesis;
}
auto Syntax::forms(HandleRange const range) const -> std::span<FormId const> {
    return std::span{child_ids_}.subspan(range.offset, range.count);
}
auto Syntax::children(FormId const id) const -> std::span<FormId const> {
    return forms(form_children_[id.value]);
}
auto Syntax::child(FormId const id, std::size_t const index) const -> FormId {
    return children(id)[index];
}
auto Syntax::range(std::span<FormId const> const ids) -> HandleRange {
    assert(child_ids_.size() + ids.size() <= std::numeric_limits<std::uint32_t>::max());
    auto const range{HandleRange{static_cast<std::uint32_t>(child_ids_.size()),
                                 static_cast<std::uint32_t>(ids.size())}};
    child_ids_.insert(child_ids_.end(), ids.begin(), ids.end());
    return range;
}

auto format_float_literal(float value) -> std::string {
    return std::format("{}f32", value);
}
auto format_float_literal(double value) -> std::string {
    auto text{std::format("{}", value)};
    if (text.find_first_of(".eE") == text.npos) {
        text += ".0";
    }
    return text;
}

auto Syntax::scalar_spelling(FormId id) const -> std::string {
    switch (kind(id)) {
        case TokenKind::integer:
            return to_string(literal_integer(id));
        case TokenKind::boolean:
            return payload(id) ? "true" : "false";
        case TokenKind::float32:
            return format_float_literal(literal_float32(id));
        case TokenKind::float64:
            return format_float_literal(literal_float64(id));
        default:
            std::unreachable();
    }
}

auto Syntax::fresh_symbol(SourceSpan const span) -> FormId {
    auto const spelling{std::format("lispb_gensym_{}", next_symbol_++)};
    auto properties{classify_word(spelling)};
    properties.spelling.set_macro_name(false);
    return add_leaf(
        add_token(TokenKind::symbol, strings_->intern(spelling), span, {}, 0, properties.spelling));
}

auto Syntax::store_literal(double value) -> std::uint32_t {
    auto index{static_cast<std::uint32_t>(float64_literals_.size())};
    float64_literals_.push_back(value);
    return index;
}
auto Syntax::store_literal(float value) -> std::uint32_t {
    auto index{static_cast<std::uint32_t>(float32_literals_.size())};
    float32_literals_.push_back(value);
    return index;
}
auto Syntax::store_literal(SignedMagnitude value) -> std::uint32_t {
    auto index{static_cast<std::uint32_t>(integer_literals_.size())};
    integer_literals_.push_back(value);
    return index;
}
auto Syntax::reference_name(FormId form) const -> ReferenceName const* {
    auto const found{reference_names_.find(text_id(form))};
    return found == reference_names_.end() ? nullptr : &found->second;
}
auto Syntax::add_token(TokenKind const kind,
                       lispb::StringId const text,
                       SourceSpan const span,
                       lispb::StringId const tag,
                       std::uint32_t payload,
                       WordSpelling spelling) -> TokenId {
    auto const id{TokenId{token_count()}};
    if ((kind == TokenKind::symbol || kind == TokenKind::string || kind == TokenKind::raw_literal ||
         kind == TokenKind::attribute) &&
        !reference_names_.contains(text)) {
        if (auto name{recognize_reference(strings(), text)}) {
            reference_names_.emplace(text, *name);
        }
    }
    if (kind == TokenKind::string) {
        auto const word{classify_word(strings().view(text))};
        spelling = word.spelling;
        payload = word.keyword_payload;
    }
    spellings_.push_back(spelling);
    token_payloads_.push_back(payload);
    token_kinds_.push_back(kind);
    token_texts_.push_back(text);
    token_spans_.push_back(span);
    token_tags_.push_back(tag);
    return id;
}

auto Syntax::add_leaf(TokenId const token, ExpansionId const expansion) -> FormId {
    auto const id{FormId{form_count()}};
    form_tokens_.push_back(token);
    form_children_.push_back({});
    form_ends_.push_back(token_spans_[token.value].end_offset);
    form_expansions_.push_back(expansion);
    return id;
}

auto Syntax::add_list(TokenId const token,
                      std::span<FormId const> const children,
                      SourceSpan const closing) -> FormId {
    assert(token_kinds_[token.value] == TokenKind::left_parenthesis);
    auto const child_range{range(children)};
    auto const id{FormId{form_count()}};
    form_tokens_.push_back(token);
    form_children_.push_back(child_range);
    form_ends_.push_back(closing.end_offset);
    form_expansions_.push_back(closing.expansion);
    return id;
}

auto Syntax::token_count() const -> std::uint32_t {
    return static_cast<std::uint32_t>(token_kinds_.size());
}

auto Syntax::form_count() const -> std::uint32_t {
    return static_cast<std::uint32_t>(form_tokens_.size());
}

void Syntax::clear() {
    evaluator_.clear();
    next_symbol_ = 0;
    integer_literals_.clear();
    float32_literals_.clear();
    float64_literals_.clear();
    reference_names_.clear();
    spellings_.assign(1, {});
    token_payloads_.assign(1, 0);
    token_kinds_.assign(1, TokenKind::end);
    token_texts_.assign(1, {});
    token_spans_.assign(1, {});
    token_tags_.assign(1, {});
    form_tokens_.assign(1, {});
    form_children_.assign(1, {});
    form_ends_.assign(1, 0);
    form_expansions_.assign(1, {});
    child_ids_.clear();
    file_forms_.clear();
}

auto Syntax::cached_forms(SourceFileId const file) const -> std::optional<HandleRange> {
    if (file.value < file_forms_.size() && file_forms_[file.value].has_value()) {
        return file_forms_[file.value];
    }
    return std::nullopt;
}

void Syntax::cache_forms(SourceFileId const file, HandleRange const forms) {
    if (file_forms_.size() <= file.value) {
        file_forms_.resize(static_cast<std::size_t>(file.value) + 1);
    }
    file_forms_[file.value] = forms;
}

auto Syntax::macro_definition(FormId form) const -> MacroDefinition {
    if (children(form).size() != 4 || !is_bare(child(form, 1)) || !is_list(child(form, 2))) {
        fail(form, "expected (defmacro name (parameters...) expression)");
    }
    if (!is_macro_name(child(form, 1))) {
        fail(form, "macro name must start with a lowercase letter and not name a built-in form");
    }
    MacroDefinition result;
    auto parameters{children(child(form, 2))};
    for (std::size_t i{}; i < parameters.size(); ++i) {
        bool variadic{keyword(parameters[i]) == LanguageKeyword::rest};
        if (variadic) {
            if (i + 2 != parameters.size()) {
                fail(form, "&rest requires one final parameter");
            }
            ++i;
        }
        auto parameter{parameters[i]};
        auto id{identifier(parameter)};
        if (!is_bare(parameter) || keyword(parameter) == LanguageKeyword::rest ||
            std::ranges::contains(result.parameters, id)) {
            fail(parameter, "invalid or duplicate macro parameter");
        }
        if (variadic) {
            result.rest = id;
        } else {
            result.parameters.push_back(id);
        }
    }
    result.body = child(form, 3);
    return result;
}

void Syntax::fail(FormId form, std::string_view message) const {
    fail(token_span(form), message);
}
void Syntax::fail(SourceSpan span, std::string_view message) const {
    sources().diagnostics().fail(sources(), span, message);
}
auto Syntax::bare_form(FormId form, std::string_view message) const -> FormId {
    if (!is_bare(form)) {
        fail(form, message);
    }
    return form;
}

auto Syntax::quoted_string(FormId form, std::string_view message) const -> StringId {
    if (kind(form) != TokenKind::string) {
        fail(form, message);
    }
    return text_id(form);
}

void Syntax::require_count(FormId form,
                           std::size_t count,
                           std::string_view message,
                           bool exact) const {
    auto const size{children(form).size()};
    if (!is_list(form) || (exact ? size != count : size < count)) {
        fail(form, message);
    }
}

auto Syntax::text_id(FormId form, std::string_view purpose) const -> StringId {
    static_cast<void>(text(form, purpose));
    return text_id(form);
}
auto Syntax::identifier(FormId form, std::string_view purpose) const -> StringId {
    auto const value{text_id(form, purpose)};
    if (kind(form) == TokenKind::string && spelling(form).generated_name()) {
        fail(form, "lispb_gensym_ is reserved for generated symbols");
    }
    return is_bare(form) ? identifier(form) : strings().intern(value);
}

auto Syntax::text(FormId const form, std::string_view const purpose) const -> std::string_view {
    if (is_list(form) || (!is_bare(form) && kind(form) != TokenKind::string)) {
        fail(token_span(form), std::format("{} must be text or a symbol", purpose));
    }
    return text(form);
}

}
