#pragma once

#include <ioj/vector.h>

#include <Math/Color.h>

namespace ioj {
inline auto to_linear_colour(Vector<double, 3> const rgb) noexcept -> FLinearColor {
    return {
        static_cast<float>(rgb.x()), static_cast<float>(rgb.y()), static_cast<float>(rgb.z()), 1.f};
}

inline auto to_linear_colour(Vector<double, 4> const rgba) noexcept -> FLinearColor {
    return {static_cast<float>(rgba.x()),
            static_cast<float>(rgba.y()),
            static_cast<float>(rgba.z()),
            static_cast<float>(rgba.w())};
}
}
