#pragma once
#include <ioj/column_math.h>

#include <algorithm>
#include <cassert>

namespace ioj {
inline void copy_vectors(VectorColumns auto const& destination, VectorColumns auto const& source) {
    assert(destination.size() == source.size());
    std::ranges::copy(source.xs(), destination.xs().begin());
    std::ranges::copy(source.ys(), destination.ys().begin());
    std::ranges::copy(source.zs(), destination.zs().begin());
}
}
