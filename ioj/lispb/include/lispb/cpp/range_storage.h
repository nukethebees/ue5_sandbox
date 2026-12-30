#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <span>

namespace lispb::cpp::ir {

template <typename T>
auto save_range(ioj::VirtualArray<T>& storage, std::span<T const> values) -> ioj::IndexSpan {
    ioj::IndexSpan const range{storage.size(), static_cast<std::uint32_t>(values.size())};
    storage.push_back(values);

    return range;
}

template <typename T>
auto range_values(ioj::VirtualArray<T> const& storage, ioj::IndexSpan range) -> std::span<T const> {
    return std::span{storage}.subspan(range.offset, range.count);
}

}
