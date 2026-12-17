#pragma once
#include <lispb/indexed_column.h>
#include <lispb/schema/semantic_range.h>

#include <cassert>
#include <cstdint>
#include <span>
#include <vector>

namespace lispb {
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
        return std::span{values_}.subspan(range.begin, range.count);
    }

  private:
    IndexedColumn<SemanticRange, Index> ranges_;
    std::vector<T> values_;
};
}
