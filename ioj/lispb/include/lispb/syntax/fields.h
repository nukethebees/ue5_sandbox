#pragma once

#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

class Sources;

class Fields {
  public:
    using Predicate = bool (*)(LanguageKeyword) noexcept;
    static auto make(Diagnostics& diagnostics,
                     Sources const& sources,
                     Tokens const& tokens,
                     Forms const& forms,
                     FormId form,
                     LanguageKeyword expected_head,
                     std::size_t positionals,
                     Predicate properties = nullptr,
                     Predicate declarations = nullptr,
                     bool allow_references = false) -> ErrorOr<Fields>;

    [[nodiscard]] auto positional(std::size_t index) const -> FormId { return positionals_[index]; }
    [[nodiscard]] auto optional(LanguageKeyword name) const -> std::optional<FormId>;
    [[nodiscard]] auto required(Diagnostics& diagnostics, LanguageKeyword name) const
        -> ErrorOr<FormId>;
    [[nodiscard]] auto declarations() const -> std::span<FormId const> { return declarations_; }
  private:
    Fields() = default;
    SourceSpan span_;
    std::vector<FormId> positionals_;
    std::vector<std::optional<FormId>> properties_;
    std::vector<FormId> declarations_;
};

} // namespace lispb
