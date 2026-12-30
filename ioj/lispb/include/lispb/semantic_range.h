#pragma once
#include <ioj/frame_array.h>
#include <ioj/index_span.h>

#include <cstdint>
#include <span>

namespace lispb {
template <typename T>
class ListColumn {
  public:
    auto append(std::span<T const> values) -> std::uint32_t {
        auto const row{ranges_.num()};
        ranges_.add(ioj::IndexSpan::from_half_open(values_.num(), values_.num() + values.size()));
        for (auto const& value : values) {
            values_.add(value);
        }
        return row;
    }

    auto operator[](std::uint32_t row) const -> std::span<T const> {
        auto const range{ranges_[row]};
        return values_.view().subspan(range.offset, range.count);
    }

  private:
    ioj::FrameArray<ioj::IndexSpan> ranges_;
    ioj::FrameArray<T> values_;
};
}
