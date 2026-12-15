#pragma once

#include <ioj/ui/types.h>

#include <Math/Color.h>

namespace ioj {
inline auto to_native(FLinearColor const colour) -> ui::Color4f {
    return {colour.R, colour.G, colour.B, colour.A};
}
}
