#pragma once

#include <ioj/sim/collision/cell_coord.h>
#include <ioj/vector_views.h>

#include <cstdint>
#include <type_traits>

namespace ioj::sim {
template <bool ReadOnly>
using CellCoordView = Vector3View<std::int32_t, ReadOnly, CellCoord>;

template <typename Table>
auto min_points(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.min_points_xs(), table.min_points_ys(), table.min_points_zs()};
}

template <typename Table>
auto max_points(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.max_points_xs(), table.max_points_ys(), table.max_points_zs()};
}

template <typename Table>
auto min_cells(Table& table) noexcept -> CellCoordView<std::is_const_v<Table>> {
    return {table.size(), table.min_cells_xs(), table.min_cells_ys(), table.min_cells_zs()};
}

template <typename Table>
auto max_cells(Table& table) noexcept -> CellCoordView<std::is_const_v<Table>> {
    return {table.size(), table.max_cells_xs(), table.max_cells_ys(), table.max_cells_zs()};
}
}
