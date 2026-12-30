#pragma once

#include <ioj/string_id.h>
#include <ioj/virtual_array.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace ioj {
class Strings;

inline constexpr std::uint32_t external_string_capacity{1u << StringId::payload_layout.bits};

class StringLookup {
  public:
    StringLookup() noexcept;
    ~StringLookup() noexcept;

    StringLookup(StringLookup const&) = delete;
    StringLookup(StringLookup&& other) noexcept;
    auto operator=(StringLookup const&) -> StringLookup& = delete;
    auto operator=(StringLookup&& other) noexcept -> StringLookup&;

    [[nodiscard]] auto find(std::string_view text, Strings const& strings) const noexcept
        -> std::optional<StringId>;
    void insert(std::string_view text, StringId id) noexcept;

  private:
    [[nodiscard]] auto find_generic(std::string_view text, Strings const& strings) const noexcept
        -> std::optional<StringId>;

    std::byte* buckets_;
    VirtualArray<std::uint32_t> counts_;
    VirtualArray<StringId> generic_;
};
}
