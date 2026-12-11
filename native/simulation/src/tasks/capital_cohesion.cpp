#include <ioj/sim/tasks/capital_cohesion.h>

#include <ioj/levels/team.h>
#include <ioj/parallel_for.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/tasks/entity_force.h>
#include <ioj/sim/tasks/influence_cell.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace ioj::sim::tasks {
namespace {
struct CapitalPositions {
    auto position(EntityId id) const -> Vector3d { return Vector3d{positions[id]}; }

    std::span<EntityId const> ids;
    std::span<Team const> teams;
    LocationTable::const_view_type positions;
};

auto coincident_direction(EntityId a, EntityId b) -> Vector3d {
    auto const first{static_cast<std::int32_t>(std::min(a.index(), b.index()))};
    auto const second{static_cast<std::int32_t>(std::max(a.index(), b.index()))};
    auto const bias{make_deterministic_integral_bias(first, second)};
    auto const angle{static_cast<double>(bias) * (6.283185307179586 / 4294967296.0)};
    Vector3d const direction{std::cos(angle), std::sin(angle), 0.};
    return a < b ? direction : -direction;
}

auto friendly_influence(InfluenceGrid const& grid,
                        std::span<float const> capital_strength,
                        std::optional<std::size_t> source,
                        Vector3d toward) -> float {
    auto const candidate{grid.cell_index(toward)};
    if (!source || !candidate) {
        return 0.f;
    }

    auto const centre{grid.cell_coordinates(*source)};
    InfluenceGrid::Coordinates const step{1, 1, 1};
    auto const offset{clamped(grid.cell_coordinates(*candidate) - centre, -step, step)};
    auto const adjacent{grid.index_at(centre + offset)};
    auto const self_force{static_cast<float>(entity_force[EntityType::CapitalShip])};
    auto const self_strength{self_force * grid.contribution_weight(*source, adjacent)};
    return capital_strength[adjacent] - self_strength;
}

auto approach_position(CapitalPositions const& capitals,
                       std::size_t row,
                       std::size_t anchor,
                       double spacing,
                       double minimum) -> Vector3d {
    auto const id{capitals.ids[row]};
    auto const current{capitals.position(id)};
    auto const centre{capitals.position(capitals.ids[anchor])};
    std::array<Vector3d, 7> const approaches{
        normalized(current - centre),
        Vector3d{1., 0., 0.},
        Vector3d{-1., 0., 0.},
        Vector3d{0., 1., 0.},
        Vector3d{0., -1., 0.},
        Vector3d{0., 0., 1.},
        Vector3d{0., 0., -1.},
    };
    auto const team{capitals.teams[row]};
    auto best_clearance{-1.};
    auto shortest{std::numeric_limits<double>::max()};
    auto goal{current};
    for (auto const axis : approaches) {
        auto const point{centre + axis * spacing};
        auto clearance{minimum * minimum};
        auto const count{capitals.ids.size()};
        for (std::size_t ally{}; ally < count; ++ally) {
            if (ally != row && ally != anchor && capitals.teams[ally] == team) {
                clearance = std::min(clearance,
                                     size_squared(point - capitals.position(capitals.ids[ally])));
            }
        }

        auto const distance{size_squared(point - current)};
        if (clearance > best_clearance || (clearance == best_clearance && distance < shortest)) {
            best_clearance = clearance;
            shortest = distance;
            goal = point;
        }
    }

    return goal;
}
}

void CapitalCohesion::plan(LevelReadAccess const& level, InfluenceGrid const& influence) {
    auto const rows{level.capitals().get_entities()};
    CapitalPositions const capitals{
        rows.entity_ids(),
        rows.teams(),
        level.entity_tables().locations.const_view<EntityType::CapitalShip>()};
    auto const& settings{influence.settings()};
    speed_ = settings.capital_speed;
    auto const minimum{static_cast<double>(settings.capital_minimum_spacing)};
    auto const maximum{static_cast<double>(settings.capital_maximum_spacing)};
    auto const spacing{(minimum + maximum) * 0.5};
    goals_.resize(capitals.positions.rows.size());
    auto const count{capitals.ids.size()};
    auto const plan_range = [&](std::size_t begin, std::size_t end) {
        for (auto row{begin}; row < end; ++row) {
            auto const id{capitals.ids[row]};
            auto const current{capitals.position(id)};
            auto const team{capitals.teams[row]};
            auto& goal{goals_[id.index()]};
            // Stop an earlier regrouping order before returning control to ordinary velocity.
            goal = {current, goal.order == Order::Regroup ? Order::Stop : Order::None};
            auto nearest{row};
            auto nearest_distance{std::numeric_limits<double>::max()};
            for (std::size_t ally{}; ally < count; ++ally) {
                if (ally == row || team != capitals.teams[ally]) {
                    continue;
                }

                auto const other{capitals.ids[ally]};
                auto const location{capitals.position(other)};
                auto const distance{size_squared(location - current)};
                if (distance < nearest_distance ||
                    (distance == nearest_distance && other < capitals.ids[nearest])) {
                    nearest = ally;
                    nearest_distance = distance;
                }
            }

            if (nearest == row) {
                continue;
            }

            if (nearest_distance < minimum * minimum) {
                auto const other{capitals.ids[nearest]};
                auto const distance{std::sqrt(nearest_distance)};
                auto const away{distance > 0.0 ? (current - capitals.position(other)) / distance
                                               : coincident_direction(id, other)};
                goal = {current + away * ((spacing - distance) * 0.5), Order::Regroup};
            } else if (nearest_distance > maximum * maximum) {
                auto const source{influence.cell_index(current)};
                auto const capital_strength{
                    influence.field_values(InfluenceField::CapitalStrength, team)};
                auto anchor{nearest};
                auto anchor_distance{nearest_distance};
                auto best_strength{-1.f};
                for (std::size_t ally{}; ally < count; ++ally) {
                    if (ally == row || team != capitals.teams[ally]) {
                        continue;
                    }
                    auto const other{capitals.ids[ally]};
                    auto const location{capitals.position(other)};
                    auto const distance{size_squared(location - current)};
                    auto const strength{
                        friendly_influence(influence, capital_strength, source, location)};
                    if (strength > best_strength ||
                        (strength == best_strength &&
                         (distance < anchor_distance ||
                          (distance == anchor_distance && other < capitals.ids[anchor])))) {
                        anchor = ally;
                        anchor_distance = distance;
                        best_strength = strength;
                    }
                }
                auto const point{approach_position(capitals, row, anchor, spacing, minimum)};
                goal = {(current + point) * 0.5, Order::Regroup};
            }
        }
    };
    constexpr std::size_t batch_size{64};
    if (count <= batch_size) {
        plan_range(0, count);
    } else {
        parallel_for((count + batch_size - 1) / batch_size,
                     [&](std::size_t begin, std::size_t end) {
                         plan_range(begin * batch_size, std::min(end * batch_size, count));
                     });
    }
}
}
