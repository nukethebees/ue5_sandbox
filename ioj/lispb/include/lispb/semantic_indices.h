#pragma once

#include <lispb/language_keyword.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstdint>
#include <limits>

namespace lispb {

class TypeId {
  public:
    static constexpr std::uint32_t index_mask{0x00ffffffu};
    static constexpr std::uint32_t kind_shift{24};
    static_assert(static_cast<std::uint32_t>(
                      std::ranges::max(language_keyword_type_declaration_values)) <= UINT8_MAX);
    static_assert(static_cast<std::uint32_t>(LanguageKeyword::Bool) <= UINT8_MAX);
    static_assert(static_cast<std::uint32_t>(LanguageKeyword::Macro) <= UINT8_MAX);
    static_assert(static_cast<std::uint32_t>(LanguageKeyword::ExportCpp) <= UINT8_MAX);

    constexpr TypeId() = default;
    constexpr TypeId(LanguageKeyword kind, std::uint32_t row)
        : value_{(static_cast<std::uint32_t>(kind) << kind_shift) | row} {
        assert(row <= index_mask);
        assert(kind == LanguageKeyword::Bool || kind == LanguageKeyword::Macro ||
               kind == LanguageKeyword::ExportCpp || is_type_declaration(kind));
    }

    auto operator<=>(TypeId const&) const = default;

    [[nodiscard]] static auto boolean() -> TypeId { return {LanguageKeyword::Bool, 0}; }
    [[nodiscard]] static auto macro() -> TypeId { return {LanguageKeyword::Macro, 0}; }
    [[nodiscard]] static auto export_cpp() -> TypeId { return {LanguageKeyword::ExportCpp, 0}; }

    [[nodiscard]] constexpr auto kind() const -> LanguageKeyword {
        return static_cast<LanguageKeyword>(value_ >> kind_shift);
    }

    [[nodiscard]] constexpr auto index() const -> std::uint32_t { return value_ & index_mask; }


  private:
    std::uint32_t value_{std::numeric_limits<std::uint32_t>::max()};
};
static_assert(sizeof(TypeId) == 4);

[[nodiscard]] constexpr auto is_valid(TypeId const id) -> bool {
    return id != TypeId{};
}

}
