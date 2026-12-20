#pragma once

#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace lispb {
class Sources;
class Strings;

class Forms {
  public:
    [[nodiscard]] auto add_leaf(TokenId token, FormKind kind, ExpansionId expansion = {}) -> FormId;
    [[nodiscard]] auto add_list(Tokens const& tokens,
                                TokenId token,
                                std::span<FormId const> children,
                                SourceSpan closing) -> FormId;

    [[nodiscard]] auto token(FormId id) const -> TokenId;
    [[nodiscard]] auto token_span(Tokens const& tokens, FormId id) const -> SourceSpan;
    [[nodiscard]] auto span(Tokens const& tokens, FormId id) const -> SourceSpan;
    [[nodiscard]] auto closing_span(Tokens const& tokens, FormId id) const -> SourceSpan;

    [[nodiscard]] auto head_form(FormId id) const -> FormId;
    [[nodiscard]] auto head(Strings const& strings, Tokens const& tokens, FormId id) const
        -> std::string_view;
    [[nodiscard]] auto head_keyword(Tokens const& tokens, FormId id) const
        -> std::optional<LanguageKeyword>;

    // Appending form IDs can invalidate views from ids() and children(). Retain FormId or FormSpan
    // across edits.
    [[nodiscard]] auto ids(FormSpan span) const -> std::span<FormId const>;
    [[nodiscard]] auto children(FormId id) const -> std::span<FormId const>;
    [[nodiscard]] auto child(FormId id, std::size_t index) const -> FormId;
    [[nodiscard]] auto append_ids(std::span<FormId const> ids) -> FormSpan;

    [[nodiscard]] auto text(Diagnostics& diagnostics,
                            Sources const& sources,
                            Tokens const& tokens,
                            FormId form,
                            std::string_view diagnostic_label) const -> ErrorOr<std::string_view>;
    [[nodiscard]] auto text_id(Diagnostics& diagnostics,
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
    std::vector<TokenId> leaf_tokens_;
    std::vector<ExpansionId> leaf_expansions_;

    std::vector<TokenId> list_tokens_;
    std::vector<ExpansionId> list_expansions_;
    std::vector<FormSpan> list_child_spans_;
    std::vector<SourceByteOffset> list_end_offsets_;

    std::vector<FormId> form_ids_;
};

}
