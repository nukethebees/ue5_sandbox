#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/index_span.h>
#include <ioj/string_encoding.h>
#include <ioj/string_lookup.h>
#include <ioj/string_slices.h>
#include <ioj/string_view.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <string_view>

namespace ioj {

class Strings {
  public:
    Strings() noexcept;
    ~Strings() noexcept = default;

    Strings(Strings const&) = delete;
    Strings(Strings&&) noexcept = default;
    auto operator=(Strings const&) -> Strings& = delete;
    auto operator=(Strings&&) noexcept -> Strings& = default;

    // Equal text, including source slices, shares one ID for the lifetime of the store.
    [[nodiscard]] auto intern(std::string_view text) noexcept -> StringId;
    [[nodiscard]] auto intern_joined(std::initializer_list<std::string_view> strs) noexcept
        -> StringId;

    [[nodiscard]] auto slice(StringId source, IndexSpan range) noexcept -> StringId;

    // Views own up to eight bytes. Longer views borrow repository storage
    // that remains stable across growth until the repository is destroyed.
    [[nodiscard]] auto view(StringId id) const noexcept -> StringView;

    [[nodiscard]] auto bytes() const noexcept -> std::span<char const> { return bytes_; }
    [[nodiscard]] auto slices() const noexcept -> StringSlices const& { return slices_; }

  private:
    [[nodiscard]] auto append_text(std::string_view text) noexcept -> IndexSpan;
    [[nodiscard]] auto intern(std::string_view text, IndexSpan source) noexcept -> StringId;

    static constexpr Positive<std::uint32_t> max_capacity{
        std::numeric_limits<std::uint32_t>::max()};

    VirtualArray<char> bytes_{max_capacity};
    StringSlices slices_;
    StringLookup lookup_;
};

}
