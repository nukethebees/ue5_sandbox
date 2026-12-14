#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reference_name.h>
#include <lispb/syntax/source_span.h>
#include <lispb/token_kind.h>
#include <lispb/word_spelling.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
namespace lispb {
class Strings;
}

namespace lispb {

class Sources;

auto format_float_literal(float value) -> std::string;
auto format_float_literal(double value) -> std::string;

class Syntax {
  public:
    Syntax(Strings& strings, Sources& sources);

    Syntax(Syntax const&) = delete;
    auto operator=(Syntax const&) -> Syntax& = delete;
    [[noreturn]] void fail(FormId form, std::string_view message) const;
    [[noreturn]] void fail(SourceSpan span, std::string_view message) const;
    auto bare_form(FormId form, std::string_view message) const -> FormId;
    auto quoted_string(FormId form, std::string_view message) const -> StringId;
    void require_count(FormId form,
                       std::size_t count,
                       std::string_view message,
                       bool exact = true) const;
    auto text(FormId form, std::string_view purpose) const -> std::string_view;
    auto text_id(FormId form, std::string_view purpose) const -> StringId;
    auto identifier(FormId form, std::string_view purpose) const -> StringId;
    auto macro_definition(FormId form) const -> MacroDefinition;
    auto evaluator() const -> Evaluator const& { return evaluator_; }
    auto evaluator() -> Evaluator& { return evaluator_; }
    [[nodiscard]] auto keyword(TokenId id) const -> std::optional<LanguageKeyword>;
    [[nodiscard]] auto keyword(FormId id) const -> std::optional<LanguageKeyword> {
        return keyword(token(id));
    }
    [[nodiscard]] auto keyword(FormId id,
                               std::string_view purpose,
                               bool (*allowed)(LanguageKeyword) noexcept) const -> LanguageKeyword;
    [[nodiscard]] auto head_keyword(FormId id) const -> std::optional<LanguageKeyword> {
        auto const items{children(id)};
        return !is_list(id) || items.empty() || !is_bare(items.front()) ? std::nullopt
                                                                        : keyword(items.front());
    }
    [[nodiscard]] auto is_macro_name(FormId id) const -> bool { return spelling(id).macro_name(); }
    [[nodiscard]] auto spelling(FormId id) const -> WordSpelling {
        return spellings_[token(id).value];
    }
    [[nodiscard]] auto has_evaluation_head(FormId id) const -> bool {
        auto word{head_keyword(id)};
        return word && is_evaluation_form(*word);
    }
    [[nodiscard]] auto is_number(FormId id) const -> bool {
        auto const type{kind(id)};
        return type == TokenKind::integer || type == TokenKind::float32 ||
               type == TokenKind::float64;
    }
    [[nodiscard]] auto scalar_spelling(FormId id) const -> std::string;
    [[nodiscard]] auto is_bare(FormId id) const -> bool { return kind(id) == TokenKind::symbol; }
    [[nodiscard]] auto payload(FormId id) const -> std::uint32_t {
        return token_payloads_[token(id).value];
    }
    [[nodiscard]] auto literal_integer(FormId id) const -> SignedMagnitude {
        return integer_literals_[payload(id)];
    }
    [[nodiscard]] auto literal_float32(FormId id) const -> float {
        return float32_literals_[payload(id)];
    }
    [[nodiscard]] auto literal_float64(FormId id) const -> double {
        return float64_literals_[payload(id)];
    }
    auto reference_name(FormId form) const -> ReferenceName const*;
    auto store_literal(SignedMagnitude value) -> std::uint32_t;
    auto store_literal(float value) -> std::uint32_t;
    auto store_literal(double value) -> std::uint32_t;
    [[nodiscard]] auto strings() const -> Strings& { return *strings_; }
    [[nodiscard]] auto sources() const -> Sources& { return *sources_; }
    [[nodiscard]] auto kind(TokenId id) const -> TokenKind;
    [[nodiscard]] auto text_id(TokenId id) const -> StringId;
    [[nodiscard]] auto identifier(TokenId id) const -> StringId;
    [[nodiscard]] auto text(TokenId id) const -> std::string_view;
    [[nodiscard]] auto tag(TokenId id) const -> std::string_view;
    [[nodiscard]] auto token_payload(TokenId id) const -> std::uint32_t {
        return token_payloads_[id.value];
    }
    [[nodiscard]] auto token_span(TokenId id) const -> SourceSpan;

    [[nodiscard]] auto token(FormId id) const -> TokenId;
    [[nodiscard]] auto kind(FormId id) const -> TokenKind;
    [[nodiscard]] auto text_id(FormId id) const -> StringId;
    [[nodiscard]] auto identifier(FormId id) const -> StringId;
    [[nodiscard]] auto text(FormId id) const -> std::string_view;
    [[nodiscard]] auto tag(FormId id) const -> std::string_view;
    [[nodiscard]] auto token_span(FormId id) const -> SourceSpan;
    [[nodiscard]] auto span(FormId id) const -> SourceSpan;
    [[nodiscard]] auto closing_span(FormId id) const -> SourceSpan;
    [[nodiscard]] auto head_symbol(FormId id) const -> StringId;
    [[nodiscard]] auto head(FormId id) const -> std::string_view;
    [[nodiscard]] auto is_list(FormId id) const -> bool;
    // Returned spans are invalidated by appending child lists. Retain handles/ranges across edits.
    [[nodiscard]] auto forms(HandleRange range) const -> std::span<FormId const>;
    [[nodiscard]] auto children(FormId id) const -> std::span<FormId const>;
    [[nodiscard]] auto child(FormId id, std::size_t index) const -> FormId;
    [[nodiscard]] auto range(std::span<FormId const> ids) -> HandleRange;

    [[nodiscard]] auto add_token(TokenKind kind,
                                 StringId text,
                                 SourceSpan span,
                                 StringId tag = {},
                                 std::uint32_t payload = {},
                                 WordSpelling spelling = {}) -> TokenId;
    [[nodiscard]] auto fresh_symbol(SourceSpan span) -> FormId;
    [[nodiscard]] auto add_leaf(TokenId token, ExpansionId expansion = {}) -> FormId;
    [[nodiscard]] auto add_list(TokenId token, std::span<FormId const> children, SourceSpan closing)
        -> FormId;
    [[nodiscard]] auto token_count() const -> std::uint32_t;
    [[nodiscard]] auto form_count() const -> std::uint32_t;
    [[nodiscard]] auto cached_forms(SourceFileId file) const -> std::optional<HandleRange>;
    void cache_forms(SourceFileId file, HandleRange forms);
    void clear();
  private:
    Evaluator evaluator_{*this};
    Strings* strings_;
    Sources* sources_;
    std::uint64_t next_symbol_{};
    std::vector<SignedMagnitude> integer_literals_;
    std::vector<float> float32_literals_;
    std::vector<double> float64_literals_;
    std::vector<std::uint32_t> token_payloads_;
    std::unordered_map<StringId, ReferenceName> reference_names_;
    std::vector<WordSpelling> spellings_;
    std::vector<TokenKind> token_kinds_;
    std::vector<StringId> token_texts_;
    std::vector<SourceSpan> token_spans_;
    std::vector<StringId> token_tags_;
    std::vector<TokenId> form_tokens_;
    std::vector<HandleRange> form_children_;
    std::vector<std::uint32_t> form_ends_;
    std::vector<ExpansionId> form_expansions_;
    std::vector<FormId> child_ids_;
    std::vector<std::optional<HandleRange>> file_forms_;
};

}
