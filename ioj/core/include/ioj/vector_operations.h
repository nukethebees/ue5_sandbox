#pragma once

#include <ioj/vector_views.h>

#include <algorithm>
#include <cassert>

namespace ioj {
inline void copy_vectors(Vec3fView<false> const destination,
                         Vec3fView<true> const source) noexcept {
    assert(destination.size() == source.size());
    std::copy_n(source.xs(), source.size(), destination.xs());
    std::copy_n(source.ys(), source.size(), destination.ys());
    std::copy_n(source.zs(), source.size(), destination.zs());
}
}
