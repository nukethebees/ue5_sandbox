#pragma once
#include <ioj/index_span.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace lispb {
inline auto declaration_range(std::size_t start, std::size_t end) -> ioj::IndexSpan {
    assert(start <= end && end <= std::numeric_limits<std::uint32_t>::max());
    return {static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(end - start)};
}

template <typename T>
class ListColumn {
  public:
    void emplace_back() { ranges_.emplace_back(); }

    auto append(std::span<T const> values) -> std::uint32_t {
        assert(ranges_.size() <= std::numeric_limits<std::uint32_t>::max());
        auto const row{static_cast<std::uint32_t>(ranges_.size())};
        emplace_back();
        set(row, values);
        return row;
    }

    void set(std::uint32_t row, std::span<T const> values) {
        assert(values_.size() + values.size() <= std::numeric_limits<std::uint32_t>::max());
        ranges_[row] = {static_cast<std::uint32_t>(values_.size()),
                        static_cast<std::uint32_t>(values.size())};
        values_.append_range(values);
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
