#pragma once

#include <ioj/vector.h>

#include <Math/Color.h>

namespace ioj {
inline auto to_linear_colour(Vector<float, 3> const rgb) noexcept -> FLinearColor {
    return {rgb.x(), rgb.y(), rgb.z(), 1.f};
}

inline auto to_linear_colour(Vector<float, 4> const rgba) noexcept -> FLinearColor {
    return {rgba.x(), rgba.y(), rgba.z(), rgba.w()};
}
}
