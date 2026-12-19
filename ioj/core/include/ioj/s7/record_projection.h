#pragma once

#include <cstddef>

namespace ioj::s7 {
template <typename IndexEnum>
struct EnumArrayProjection {
    template <std::size_t Index>
    static constexpr auto& get(auto& value) {
        return value[static_cast<IndexEnum>(Index)];
    }
};
}
