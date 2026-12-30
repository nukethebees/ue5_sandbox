#pragma once

#include <ioj/virtual_array.h>

#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <optional>
#include <span>
#include <string_view>

namespace lispb {
class Forms {
  public:
    explicit Forms(Tokens const& tokens)
        : tokens_{tokens} {}

    [[nodiscard]] auto add_leaf(TokenId token, FormKind kind, ExpansionId expansion = {}) -> FormId;
    [[nodiscard]] auto
        add_list(TokenId token, std::span<FormId const> children, SourceSpan end_span) -> FormId;

    [[nodiscard]] auto token(FormId id) const -> TokenId;
    [[nodiscard]] auto token_span(FormId id) const -> SourceSpan;
    [[nodiscard]] auto span(FormId id) const -> SourceSpan;

    [[nodiscard]] auto head_keyword(FormId id) const -> std::optional<LanguageKeyword>;

    // Views from ids() and children() remain valid across appends.
    [[nodiscard]] auto ids(FormSpan span) const -> std::span<FormId const>;
    // Requires a valid list form.
    [[nodiscard]] auto children(FormId id) const -> std::span<FormId const>;
    [[nodiscard]] auto append_ids(std::span<FormId const> ids) -> FormSpan;

    [[nodiscard]] auto text_id(Diagnostics& diagnostics,
                               FormId form,
                               std::string_view diagnostic_label) const -> ErrorOr<StringId>;
    [[nodiscard]] auto identifier(Diagnostics& diagnostics,
                                  FormId form,
                                  std::string_view diagnostic_label) const -> ErrorOr<StringId>;

  private:
    Tokens const& tokens_;

    ioj::VirtualArray<TokenId> leaf_tokens_;
    ioj::VirtualArray<ExpansionId> leaf_expansions_;

    ioj::VirtualArray<TokenId> list_tokens_;
    ioj::VirtualArray<ExpansionId> list_expansions_;
    ioj::VirtualArray<FormSpan> list_child_spans_;
    ioj::VirtualArray<SourceByteOffset> list_end_offsets_;

    ioj::VirtualArray<FormId> form_ids_;
};

}
