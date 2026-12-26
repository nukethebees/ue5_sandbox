#pragma once

#include <ioj/vector_views.h>

#include <type_traits>

namespace ioj::sim {
template <typename Table>
auto locations(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.locations_xs(), table.locations_ys(), table.locations_zs()};
}

template <typename Table>
auto velocities(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.velocities_xs(), table.velocities_ys(), table.velocities_zs()};
}

template <typename Table>
auto rotations(Table& table) noexcept -> Quat4fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.rotations_xs(),
        table.rotations_ys(),
        table.rotations_zs(),
        table.rotations_ws(),
    };
}

template <typename Table>
auto orientations(Table& table) noexcept -> Quat4fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.orientations_xs(),
        table.orientations_ys(),
        table.orientations_zs(),
        table.orientations_ws(),
    };
}

template <typename Table>
auto current(Table& table) noexcept -> Quat4fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.current_xs(),
        table.current_ys(),
        table.current_zs(),
        table.current_ws(),
    };
}

template <typename Table>
auto desired(Table& table) noexcept -> Quat4fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.desired_xs(),
        table.desired_ys(),
        table.desired_zs(),
        table.desired_ws(),
    };
}

template <typename Table>
auto directions(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.directions_xs(), table.directions_ys(), table.directions_zs()};
}

template <typename Table>
auto origins(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.origins_xs(), table.origins_ys(), table.origins_zs()};
}

template <typename Table>
auto base_velocities(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.base_velocities_xs(),
        table.base_velocities_ys(),
        table.base_velocities_zs(),
    };
}

template <typename Table>
auto emission_directions(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.emission_directions_xs(),
        table.emission_directions_ys(),
        table.emission_directions_zs(),
    };
}

template <typename Table>
auto target_locations(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.target_locations_xs(),
        table.target_locations_ys(),
        table.target_locations_zs(),
    };
}

template <typename Table>
auto target_velocities(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {
        table.size(),
        table.target_velocities_xs(),
        table.target_velocities_ys(),
        table.target_velocities_zs(),
    };
}
}
