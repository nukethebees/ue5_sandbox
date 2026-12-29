#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/index_span.h>
#include <ioj/string_id.h>
#include <ioj/virtual_array.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <unordered_map>

namespace ioj {

// Grow without relocating existing text.
class Strings {
  public:
    Strings() { slices_.emplace_back(); } // StringId{} denotes the empty string.

    // Equal text, including source slices, shares one ID for the lifetime of the store.
    [[nodiscard]] auto intern(std::string_view text) -> StringId;
    [[nodiscard]] auto slice(StringId source, IndexSpan range) -> StringId;
    [[nodiscard]] auto view(StringId id) const -> std::string_view;

  private:
    [[nodiscard]] auto slice_record(StringId id) const -> IndexSpan;
    [[nodiscard]] auto append_text(std::string_view text) -> IndexSpan;
    [[nodiscard]] auto intern(std::string_view text, IndexSpan source) -> StringId;

    static constexpr Positive<std::uint32_t> max_capacity{
        std::numeric_limits<std::uint32_t>::max()};

    VirtualArray<char> bytes_{max_capacity};
    VirtualArray<IndexSpan> slices_{max_capacity};
    std::unordered_multimap<std::size_t, StringId> interned_;
};

}
