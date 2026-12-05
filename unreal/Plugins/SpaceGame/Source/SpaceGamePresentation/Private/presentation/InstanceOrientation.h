#pragma once

#include <ioj/presentation/column_views.h>

#include <Math/Quat.h>

namespace ioj {
inline auto instance_orientation(presentation::QuaternionColumns const& columns, std::size_t row)
    -> FQuat {
    return FQuat{columns[0][row], columns[1][row], columns[2][row], columns[3][row]};
}
}
