#pragma once
#include <ioj/index_span.h>

#include <cassert>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace lispb {
template <typename T>
class ListColumn {
  public:
    auto append(std::span<T const> values) -> std::uint32_t {
        assert(ranges_.size() <= std::numeric_limits<std::uint32_t>::max());
        auto const row{static_cast<std::uint32_t>(ranges_.size())};
        ranges_.push_back(
            ioj::IndexSpan::from_half_open(values_.size(), values_.size() + values.size()));
        values_.append_range(values);
        return row;
    }

    auto operator[](std::uint32_t row) const -> std::span<T const> {
        auto const range{ranges_[row]};
        return std::span{values_}.subspan(range.offset, range.count);
    }

  private:
    std::vector<ioj::IndexSpan> ranges_;
    std::vector<T> values_;
};
}
