#pragma once

#include <lispb/language_keyword.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstdint>

namespace lispb {

static_assert(static_cast<std::uint32_t>(
                  std::ranges::max(language_keyword_schema_declaration_values)) <= UINT8_MAX);

struct DeclarationHandle {
    static constexpr std::uint32_t index_mask{0x00ffffffu};
    static constexpr std::uint32_t kind_shift{24};

    std::uint32_t value{};
    [[nodiscard]] auto kind() const -> LanguageKeyword {
        return static_cast<LanguageKeyword>(value >> kind_shift);
    }

    [[nodiscard]] auto index() const -> std::uint32_t {
        assert((value & index_mask) != 0);
        return (value & index_mask) - 1;
    }

    auto operator<=>(DeclarationHandle const&) const = default;
};

} // namespace lispb
