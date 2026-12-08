#pragma once

#include <ioj/presentation/column_views.h>

#include <Math/Quat.h>

namespace ioj {
template <typename Quat = FQuat>
inline auto instance_orientation(presentation::QuaternionColumns const& columns, std::size_t row)
    -> Quat {
    return Quat{columns[0][row], columns[1][row], columns[2][row], columns[3][row]};
}
}
