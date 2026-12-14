#pragma once

#include <lispb/language_keyword.h>

#include <algorithm>
#include <compare>
#include <cstdint>
namespace lispb::kernel {

static_assert(static_cast<std::uint32_t>(
                  std::ranges::max(language_keyword_kernel_operation_values)) <= UINT8_MAX);

struct OperationId {
    static constexpr std::uint32_t index_mask{0x00ffffffu};
    static constexpr std::uint32_t kind_shift{24};

    std::uint32_t value{static_cast<std::uint32_t>(lispb::LanguageKeyword::map) << kind_shift};
    auto kind() const -> lispb::LanguageKeyword {
        return static_cast<lispb::LanguageKeyword>(value >> kind_shift);
    }
    auto index() const -> std::uint32_t { return value & index_mask; }
    auto operator<=>(OperationId const&) const = default;
};

}
