#pragma once

#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/indices.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

class Sources;

class Fields {
  public:
    static auto make(Diagnostics& diagnostics,
                     Sources const& sources,
                     Tokens const& tokens,
                     Forms const& forms,
                     FormId form,
                     LanguageKeyword expected_head,
                     std::size_t positionals,
                     bool allow_references = false) -> ErrorOr<Fields>;

    [[nodiscard]] auto positional(Forms const& forms, std::size_t index) const -> FormId;
    [[nodiscard]] auto optional(Tokens const& tokens,
                                Forms const& forms,
                                LanguageKeyword name) const -> std::optional<FormId>;
    [[nodiscard]] auto required(Diagnostics& diagnostics,
                                Sources const& sources,
                                Tokens const& tokens,
                                Forms const& forms,
                                LanguageKeyword name) const -> ErrorOr<FormId>;

    [[nodiscard]] auto declarations() const -> std::span<FormId const>;

    auto validate(Diagnostics& diagnostics,
                  Sources const& sources,
                  Tokens const& tokens,
                  Forms const& forms,
                  bool (*properties)(LanguageKeyword) noexcept = nullptr,
                  bool (*declarations)(LanguageKeyword) noexcept = nullptr) const -> DiagnosticId;
  private:
    Fields() = default;
    FormId form_;
    std::vector<std::uint32_t> property_indices_;
    std::vector<FormId> declarations_;
};

} // namespace lispb
