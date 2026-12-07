#include "attack_flank.h"

#include <ioj/settings/influence_grid.h>
#include <ioj/sim/tasks/influence_cell.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>

namespace ioj::sim::tasks {
namespace {
struct RoutePoint {
    Vector3d position;
    std::size_t cell;
};

struct LegExposure {
    double total{};
    float peak_loss{};
    std::size_t peak_cell{};
};

struct AttackCorridor {
    auto measure(RoutePoint from, RoutePoint to, double distance) const -> LegExposure;

    InfluenceGrid const& grid;
    std::span<float const> losses;
    std::size_t start_cell;
    std::size_t target_cell;
};

auto AttackCorridor::measure(RoutePoint from, RoutePoint to, double distance) const -> LegExposure {
    auto coordinates{grid.cell_coordinates(from.cell)};
    auto const destination{grid.cell_coordinates(to.cell)};
    auto const origin{grid.origin()};
    auto const cell_size{grid.cell_size()};
    auto const delta{to.position - from.position};
    InfluenceGrid::Coordinates step{};
    Vector3d next_crossing{1., 1., 1.};
    Vector3d crossing_interval{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (coordinates[axis] != destination[axis]) {
            step[axis] = delta[axis] > 0. ? 1 : -1;
            auto const face{coordinates[axis] + (step[axis] > 0 ? 1 : 0)};
            auto const boundary{origin[axis] + face * cell_size[axis]};
            next_crossing[axis] = (boundary - from.position[axis]) / delta[axis];
            crossing_interval[axis] = cell_size[axis] / std::abs(delta[axis]);
        }
    }

    // Integrate over the distance actually flown inside each cell, including the waypoint cell.
    LegExposure exposure{};
    double entry{};
    for (;;) {
        auto const exit{std::min({1., next_crossing.x(), next_crossing.y(), next_crossing.z()})};
        auto const cell{grid.index_at(coordinates)};
        if (cell != start_cell && cell != target_cell && exit > entry) {
            auto const loss{losses[cell]};
            exposure.total += loss * ((exit - entry) * distance);
            if (loss > exposure.peak_loss) {
                exposure.peak_loss = loss;
                exposure.peak_cell = cell;
            }
        }

        if (exit == 1.) {
            return exposure;
        }

        for (std::size_t axis{}; axis < 3; ++axis) {
            if (next_crossing[axis] == exit) {
                coordinates[axis] += step[axis];
                next_crossing[axis] = coordinates[axis] == destination[axis]
                                        ? 1.
                                        : next_crossing[axis] + crossing_interval[axis];
            }
        }
        entry = std::max(entry, exit);
    }
}
}

auto attack_flank_cell(InfluenceGrid const& grid, Team team, Vector3d start, Vector3d target)
    -> std::optional<std::uint32_t> {
    auto const start_cell{grid.cell_index(start)};
    auto const target_cell{grid.cell_index(target)};
    if (!start_cell || !target_cell || *start_cell == *target_cell) {
        return std::nullopt;
    }

    RoutePoint const from{start, *start_cell};
    RoutePoint const to{target, *target_cell};
    AttackCorridor const corridor{grid,
                                  grid.field_values(InfluenceField::RecentCombatLosses, team),
                                  *start_cell,
                                  *target_cell};
    auto const delta{target - start};
    auto const direct_distance{size(delta)};
    auto const direct{corridor.measure(from, to, direct_distance)};
    auto const& settings{grid.settings()};
    if (direct.total == 0. || direct.peak_loss < settings.flank_loss_threshold) {
        return std::nullopt;
    }

    // Try both sides of the hottest cell on the two axes transverse to the main approach.
    auto const travel_in_cells{abs(delta / grid.cell_size())};
    auto const forward_axis{std::ranges::max_element(travel_in_cells.elements) -
                            travel_in_cells.elements.begin()};
    auto const hotspot{grid.cell_coordinates(direct.peak_cell)};
    auto const dimensions{grid.dimensions()};
    auto const max_distance{direct_distance * (1. + settings.flank_maximum_extra_distance)};
    auto const max_exposure{direct.total * (1. - settings.flank_minimum_exposure_reduction)};
    double best_exposure{};
    double best_distance{};
    std::optional<std::uint32_t> best_cell;
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (axis == static_cast<std::size_t>(forward_axis)) {
            continue;
        }

        for (int const offset : {-2, -1, 1, 2}) {
            auto const side{static_cast<std::int64_t>(hotspot[axis]) + offset};
            if (side < 0 || side >= dimensions[axis]) {
                continue;
            }

            auto coordinates{hotspot};
            coordinates[axis] = static_cast<std::int32_t>(side);
            auto const cell{grid.index_at(coordinates)};
            if (cell == *start_cell || cell == *target_cell) {
                continue;
            }

            RoutePoint const via{grid.cell_centre(cell), cell};
            auto const first_distance{size(via.position - start)};
            auto const second_distance{size(target - via.position)};
            auto const distance{first_distance + second_distance};
            if (distance > max_distance) {
                continue;
            }

            auto const exposure{corridor.measure(from, via, first_distance).total +
                                corridor.measure(via, to, second_distance).total};
            if (exposure >= direct.total || exposure > max_exposure) {
                continue;
            }

            if (!best_cell || exposure < best_exposure ||
                (exposure == best_exposure &&
                 (distance < best_distance || (distance == best_distance && cell < *best_cell)))) {
                best_exposure = exposure;
                best_distance = distance;
                best_cell = static_cast<std::uint32_t>(cell);
            }
        }
    }

    return best_cell;
}
}
