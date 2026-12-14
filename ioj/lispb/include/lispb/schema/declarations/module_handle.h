#pragma once

#include <lispb/language_keyword.h>

#include <cassert>
#include <compare>
#include <cstdint>

namespace lispb {

static_assert(static_cast<std::uint32_t>(LanguageKeyword::schema_module) <= UINT8_MAX);
static_assert(static_cast<std::uint32_t>(LanguageKeyword::settings_module) <= UINT8_MAX);
static_assert(static_cast<std::uint32_t>(LanguageKeyword::umbrella_module) <= UINT8_MAX);

struct ModuleHandle {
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
    auto operator<=>(ModuleHandle const&) const = default;
};

} // namespace lispb
