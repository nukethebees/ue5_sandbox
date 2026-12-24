#pragma once

#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

class Sources;

[[nodiscard]] auto property_key(Tokens const& tokens,
                                Forms const& forms,
                                std::span<FormId const> parts) -> std::optional<FormId>;

struct ClassifiedForm {
    FormId form;
    LanguageKeyword keyword;
};

class Fields {
  public:
    using Predicate = bool (*)(LanguageKeyword) noexcept;
    static auto make(Diagnostics& diagnostics,
                     Sources const& sources,
                     Tokens const& tokens,
                     Forms const& forms,
                     ClassifiedForm declaration,
                     std::size_t positionals,
                     Predicate properties = nullptr,
                     Predicate declarations = nullptr) -> ErrorOr<Fields>;

    [[nodiscard]] auto positional(std::size_t index) const -> FormId { return positionals_[index]; }
    [[nodiscard]] auto optional(LanguageKeyword name) const -> std::optional<FormId>;
    [[nodiscard]] auto required(Diagnostics& diagnostics, LanguageKeyword name) const
        -> ErrorOr<FormId>;
    [[nodiscard]] auto declarations() const -> std::span<ClassifiedForm const> {
        return declarations_;
    }

    [[nodiscard]] auto references() const -> std::span<FormId const> { return references_; }

  private:
    Fields() = default;

    SourceSpan span_;
    std::vector<FormId> positionals_;
    std::vector<ClassifiedForm> properties_;
    std::vector<ClassifiedForm> declarations_;
    std::vector<FormId> references_;
};

} // namespace lispb
