#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/detail/string_lookup.h>
#include <ioj/index_span.h>
#include <ioj/string_encoding.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <limits>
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
    [[nodiscard]] auto slice(StringId source, IndexSpan range) noexcept -> StringId;

    // Embedded views expire when the buffer is reused or destroyed.
    // External views remain stable across repository growth.
    [[nodiscard]] auto view(StringId id, StringDecodeBuffer& buffer) const noexcept
        -> std::string_view;

  private:
    friend class detail::StringLookup;

    [[nodiscard]] auto view_external(StringId id) const noexcept -> std::string_view;
    [[nodiscard]] auto external_span(StringId id) const noexcept -> IndexSpan;
    [[nodiscard]] auto append_text(std::string_view text) noexcept -> IndexSpan;
    [[nodiscard]] auto intern(std::string_view text, IndexSpan source) noexcept -> StringId;

    static constexpr Positive<std::uint32_t> max_capacity{
        std::numeric_limits<std::uint32_t>::max()};

    VirtualArray<char> bytes_{max_capacity};
    VirtualArray<IndexSpan> slices_{Positive<std::uint32_t>{detail::external_string_capacity}};
    detail::StringLookup lookup_;
};

}
