#pragma once
#include <ioj/index_span.h>

#include <lispb/indexed_column.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

namespace lispb {
inline auto declaration_range(std::size_t start, std::size_t end) -> ioj::IndexSpan {
    assert(start <= end && end <= UINT32_MAX);
    return {static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(end - start)};
}

template <typename Id>
auto declaration_ids(ioj::IndexSpan range) {
    return std::views::iota(range.offset, range.offset + range.count) |
           std::views::transform([](std::uint32_t offset) { return Id{offset + 1}; });
}

template <typename T, typename Index>
class ListColumn {
  public:
    using Id = typename Index::id_type;
    void emplace_back() { ranges_.emplace_back(); }

    void set(Id id, std::span<T const> values) {
        assert(values_.size() + values.size() <= UINT32_MAX);
        ranges_[id] = {static_cast<std::uint32_t>(values_.size()),
                       static_cast<std::uint32_t>(values.size())};
        values_.append_range(values);
    }

    auto operator[](Id id) const -> std::span<T const> {
        auto const range{ranges_[id]};
        return std::span{values_}.subspan(range.offset, range.count);
    }

  private:
    IndexedColumn<ioj::IndexSpan, Index> ranges_;
    std::vector<T> values_;
};
}
