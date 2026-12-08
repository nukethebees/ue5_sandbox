#pragma once
#include <ioj/column_math.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>

namespace ioj {
inline void copy_vectors(VectorColumns auto const& destination, VectorColumns auto const& source) {
    assert(destination.num() == source.num());
    std::ranges::copy(source.xs(), destination.xs().begin());
    std::ranges::copy(source.ys(), destination.ys().begin());
    std::ranges::copy(source.zs(), destination.zs().begin());
}

inline void write_scaled_vectors(VectorColumns auto const& destination,
                                 VectorColumns auto const& source,
                                 std::span<float const> factors,
                                 float scale) {
    auto const count{factors.size()};
    assert(destination.num() == count && source.num() == count);
    auto const dx{destination.xs()};
    auto const dy{destination.ys()};
    auto const dz{destination.zs()};
    auto const sx{source.xs()};
    auto const sy{source.ys()};
    auto const sz{source.zs()};
    for (std::size_t row{}; row < count; ++row) {
        auto const factor{factors[row] * scale};
        dx[row] = sx[row] * factor;
        dy[row] = sy[row] * factor;
        dz[row] = sz[row] * factor;
    }
}
}
