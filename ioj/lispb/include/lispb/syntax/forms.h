#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace lispb {
class Sources;
class Strings;

class Forms {
  public:
    Forms();

    [[nodiscard]] auto count() const -> std::uint32_t;
    [[nodiscard]] auto add_leaf(Tokens const& tokens, TokenId token, ExpansionId expansion = {})
        -> FormId;
    [[nodiscard]] auto add_list(Tokens const& tokens,
                                TokenId token,
                                std::span<FormId const> children,
                                SourceSpan closing) -> FormId;

    [[nodiscard]] auto token(FormId id) const -> TokenId;
    [[nodiscard]] auto token_span(Tokens const& tokens, FormId id) const -> SourceSpan;
    [[nodiscard]] auto span(Tokens const& tokens, FormId id) const -> SourceSpan;
    [[nodiscard]] auto closing_span(Tokens const& tokens, FormId id) const -> SourceSpan;

    [[nodiscard]] auto head_symbol(Tokens const& tokens, FormId id) const -> StringId;
    [[nodiscard]] auto head(Strings const& strings, Tokens const& tokens, FormId id) const
        -> std::string_view;
    [[nodiscard]] auto head_keyword(Tokens const& tokens, FormId id) const
        -> std::optional<LanguageKeyword>;
    [[nodiscard]] auto is_list(Tokens const& tokens, FormId id) const -> bool;
    [[nodiscard]] auto is_bare(Tokens const& tokens, FormId id) const -> bool;

    // Returned spans are invalidated by appending child lists. Retain handles/ranges across edits.
    [[nodiscard]] auto items(HandleRange range) const -> std::span<FormId const>;
    [[nodiscard]] auto children(FormId id) const -> std::span<FormId const>;
    [[nodiscard]] auto child(FormId id, std::size_t index) const -> FormId;
    [[nodiscard]] auto range(std::span<FormId const> ids) -> HandleRange;

    [[nodiscard]] auto cached_forms(SourceFileId file) const -> std::optional<HandleRange>;
    void cache_forms(SourceFileId file, HandleRange forms);

    [[nodiscard]] auto text(Diagnostics& diagnostics,
                            Sources const& sources,
                            Tokens const& tokens,
                            FormId form,
                            std::string_view diagnostic_label) const -> ErrorOr<std::string_view>;
    [[nodiscard]] auto text_id(Diagnostics& diagnostics,
                               Sources const& sources,
                               Tokens const& tokens,
                               FormId form,
                               std::string_view diagnostic_label) const -> ErrorOr<StringId>;
    [[nodiscard]] auto identifier(Diagnostics& diagnostics,
                                  Sources const& sources,
                                  Tokens const& tokens,
                                  FormId form,
                                  std::string_view diagnostic_label) const -> ErrorOr<StringId>;
    [[nodiscard]] auto keyword(Diagnostics& diagnostics,
                               Sources const& sources,
                               Tokens const& tokens,
                               FormId id,
                               std::string_view diagnostic_label,
                               bool (*allowed)(LanguageKeyword) noexcept) const
        -> ErrorOr<LanguageKeyword>;

  private:
    std::vector<TokenId> form_tokens_;
    std::vector<HandleRange> form_children_;
    std::vector<std::uint32_t> form_ends_;
    std::vector<ExpansionId> form_expansions_;

    std::vector<FormId> child_ids_;
    std::vector<std::optional<HandleRange>> file_forms_;
};

}
