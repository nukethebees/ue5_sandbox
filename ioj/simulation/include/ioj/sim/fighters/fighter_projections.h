#pragma once

#include <ioj/vector_views.h>

#include <type_traits>

namespace ioj::sim {
template <typename Table>
auto desired_move_locations(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.desired_move_locations_xs(),
        table.desired_move_locations_ys(),
        table.desired_move_locations_zs(),
    };
}

template <typename Table>
auto desired_aiming_directions(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.desired_aiming_directions_xs(),
        table.desired_aiming_directions_ys(),
        table.desired_aiming_directions_zs(),
    };
}

template <typename Table>
auto movement_directions(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.movement_directions_xs(),
        table.movement_directions_ys(),
        table.movement_directions_zs(),
    };
}

template <typename Table>
auto separation_steering(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.separation_steering_xs(),
        table.separation_steering_ys(),
        table.separation_steering_zs(),
    };
}
}
