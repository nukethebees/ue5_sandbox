#pragma once

#include <ioj/srgb_colour.h>

#include <Math/Color.h>

namespace ioj {
inline auto to_unreal(SrgbColour const colour) -> FColor {
    return {colour.r, colour.g, colour.b, colour.a};
}
}
