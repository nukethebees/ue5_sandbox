#include <ioj/sim/tasks/defence_planner.h>

#include <ioj/enum_traits.h>
#include <ioj/sim/tasks/entity_force.h>
#include <ioj/sim/tasks/fighter_squads.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace ioj::sim::tasks {
namespace defence_detail {
inline constexpr float fighter_force{static_cast<float>(entity_force[EntityType::Fighter])};

template <typename Visit>
void visit_neighbours(InfluenceGrid const& grid, std::size_t index, Visit visit) {
    auto const centre{grid.cell_coordinates(index)};
    auto const dims{grid.dimensions()};
    auto const x_end{std::min(centre.x() + 2, dims.x())};
    auto const y_end{std::min(centre.y() + 2, dims.y())};
    auto const z_end{std::min(centre.z() + 2, dims.z())};
    for (auto z{std::max(centre.z() - 1, 0)}; z < z_end; ++z) {
        for (auto y{std::max(centre.y() - 1, 0)}; y < y_end; ++y) {
            for (auto x{std::max(centre.x() - 1, 0)}; x < x_end; ++x) {
                visit(grid.index_at({x, y, z}));
            }
        }
    }
}

void adjust_force(InfluenceGrid const& grid,
                  std::span<float> deficits,
                  std::size_t cell,
                  float force) {
    visit_neighbours(grid, cell, [&](std::size_t neighbour) {
        deficits[neighbour] -= force * grid.contribution_weight(cell, neighbour);
    });
}

void adjust_present_squad(InfluenceGrid const& grid,
                          std::span<float> deficits,
                          FighterSquad const& squad,
                          LocationTable::const_view_type locations,
                          float force) {
    for (auto const member : squad.live_members()) {
        if (auto const source{grid.cell_index(Vector3d{locations[member]})}) {
            adjust_force(grid, deficits, *source, force);
        }
    }
}

auto present_force(InfluenceGrid const& grid,
                   FighterSquad const& squad,
                   LocationTable::const_view_type locations,
                   std::size_t target) -> float {
    float force{};
    for (auto const member : squad.live_members()) {
        if (auto const source{grid.cell_index(Vector3d{locations[member]})}) {
            force += fighter_force * grid.contribution_weight(*source, target);
        }
    }
    return force;
}

void find_peaks(InfluenceGrid const& grid,
                Team team,
                std::span<float const> deficits,
                std::pmr::vector<std::size_t>& peaks,
                std::span<std::uint8_t> blocked) {
    peaks.clear();
    auto const desired{grid.field_values(InfluenceField::DesiredFighterStrength, team)};
    auto const count{desired.size()};
    for (std::size_t cell{}; cell < count; ++cell) {
        if (deficits[cell] <= 0.f || desired[cell] <= 0.f) {
            continue;
        }

        bool peak{true};
        visit_neighbours(grid, cell, [&](std::size_t neighbour) {
            if (deficits[neighbour] > deficits[cell]) {
                peak = false;
            }
        });
        if (peak) {
            peaks.push_back(cell);
        }
    }

    std::ranges::sort(peaks, [&](auto lhs, auto rhs) {
        return deficits[lhs] == deficits[rhs] ? lhs < rhs : deficits[lhs] > deficits[rhs];
    });
    std::ranges::fill(blocked, 0);
    std::erase_if(peaks, [&](std::size_t cell) {
        if (blocked[cell]) {
            return true;
        }
        visit_neighbours(grid, cell, [&](std::size_t neighbour) { blocked[neighbour] = 1; });
        return false;
    });
}
}

void plan_squad_defence(InfluenceGrid& grid,
                        std::span<FighterSquad const> squads,
                        std::span<std::size_t const> spare_indices,
                        LocationTable::const_view_type fighter_locations,
                        std::pmr::vector<std::size_t>& squad_cells,
                        std::pmr::memory_resource& scratch) {
    using namespace defence_detail;
    squad_cells.resize(squads.size(), std::dynamic_extent);
    std::pmr::vector<std::size_t> const previous{squad_cells, &scratch};
    std::ranges::fill(squad_cells, std::dynamic_extent);
    if (spare_indices.empty()) {
        return;
    }

    auto const cell_count{grid.cell_count()};
    std::pmr::vector<float> deficits(cell_count, &scratch);
    std::pmr::vector<std::uint8_t> blocked(cell_count, &scratch);
    std::pmr::vector<std::size_t> peaks{&scratch};
    for (auto team : EnumTraits<Team>::values) {
        if (std::ranges::none_of(spare_indices,
                                 [&](auto index) { return squads[index].team == team; })) {
            continue;
        }
        std::ranges::copy(grid.field_values(InfluenceField::ProtectionDeficit, team),
                          deficits.begin());

        // Evaluate demand without last round's guards, including those already holding position.
        for (auto const index : spare_indices) {
            auto const& squad{squads[index]};
            if (squad.team == team && previous[index] != std::dynamic_extent) {
                adjust_present_squad(grid, deficits, squad, fighter_locations, -fighter_force);
            }
        }
        find_peaks(grid, team, deficits, peaks, blocked);
        auto const reserve{[&](std::size_t index, std::size_t cell) {
            float const force{static_cast<float>(squads[index].count) * fighter_force};
            squad_cells[index] = cell;
            grid.commit_force(cell, team, force);
            adjust_force(grid, deficits, cell, force);
        }};
        for (auto const cell : peaks) {
            for (auto const index : spare_indices) {
                if (deficits[cell] <= 0.f) {
                    break;
                }
                if (squads[index].team == team && previous[index] == cell) {
                    reserve(index, cell);
                }
            }
        }

        // Released guards and previously idle squads contribute at their actual positions until
        // sent elsewhere.
        for (auto const index : spare_indices) {
            auto const& squad{squads[index]};
            if (squad.team == team && previous[index] != std::dynamic_extent &&
                squad_cells[index] == std::dynamic_extent) {
                adjust_present_squad(grid, deficits, squad, fighter_locations, fighter_force);
            }
        }
        for (auto const cell : peaks) {
            auto const destination{grid.cell_centre(cell)};
            while (deficits[cell] > 0.f) {
                auto nearest{std::dynamic_extent};
                auto distance{std::numeric_limits<double>::infinity()};
                for (auto const index : spare_indices) {
                    auto const& squad{squads[index]};
                    if (squad.team != team || squad_cells[index] != std::dynamic_extent) {
                        continue;
                    }
                    auto const distance_squared{size_squared(squad.centre - destination)};
                    auto const force{static_cast<float>(squad.count) * fighter_force};
                    if (distance_squared < distance &&
                        force > present_force(grid, squad, fighter_locations, cell)) {
                        nearest = index;
                        distance = distance_squared;
                    }
                }
                if (nearest == std::dynamic_extent) {
                    break;
                }
                adjust_present_squad(
                    grid, deficits, squads[nearest], fighter_locations, -fighter_force);
                reserve(nearest, cell);
            }
        }
    }
}
}
