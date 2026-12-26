#pragma once

#include <ioj/vector_views.h>

#include <type_traits>

namespace ioj::sim {
template <typename Table>
auto fire_point_locations(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.fire_point_locations_xs(),
        table.fire_point_locations_ys(),
        table.fire_point_locations_zs(),
    };
}
}
