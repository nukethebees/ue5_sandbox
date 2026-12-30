#include <ioj/levels/minefield.h>

#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ioj::levels {
namespace {
using AxisPositionCount = std::uint32_t;

// Candidate mine centres arranged symmetrically about the field centre.
struct MinePlacementGrid {
    std::array<AxisPositionCount, 3> positions_per_axis{};
    Vector3f centre_spacing{};
};

auto make_grid(Vector3f placement_half_extents, Vector3f minimum_spacing, float requested_spacing)
    -> MinePlacementGrid {
    MinePlacementGrid result;
    for (std::size_t axis{}; axis < 3; ++axis) {
        auto const step{std::max(minimum_spacing[axis], requested_spacing)};
        result.centre_spacing[axis] = step;
        result.positions_per_axis[axis] =
            1U + static_cast<std::uint32_t>(2.f * placement_half_extents[axis] / step);
    }
    return result;
}

auto collect_candidate_positions(Minefield const& field,
                                 Vector3f mine_half_extents,
                                 MinePlacementGrid const& grid,
                                 VirtualArray<Vector3f>* output) -> std::uint64_t {
    auto const [columns, rows, layers]{grid.positions_per_axis};
    auto const offset = [](AxisPositionCount index, AxisPositionCount axis_count, float step) {
        return (static_cast<float>(index) - 0.5f * static_cast<float>(axis_count - 1)) * step;
    };
    std::uint64_t count{};
    for (std::uint32_t z{}; z < layers; ++z) {
        for (std::uint32_t y{}; y < rows; ++y) {
            for (std::uint32_t x{}; x < columns; ++x) {
                Vector3f const candidate_centre{offset(x, columns, grid.centre_spacing.x()),
                                                offset(y, rows, grid.centre_spacing.y()),
                                                offset(z, layers, grid.centre_spacing.z())};
                if (field.shape == MinefieldShape::Sphere) {
                    Vector3f const farthest_corner{
                        std::abs(candidate_centre.x()) + mine_half_extents.x(),
                        std::abs(candidate_centre.y()) + mine_half_extents.y(),
                        std::abs(candidate_centre.z()) + mine_half_extents.z()};
                    if (size_squared(farthest_corner) > field.radius * field.radius) {
                        continue;
                    }
                }
                ++count;
                if (output != nullptr) {
                    output->push_back(candidate_centre);
                } else if (count == field.count) {
                    return count;
                }
            }
        }
    }
    return count;
}

// A sphere can admit more boxes with a centred row than with two rows straddling its centre.
auto find_fitting_grid(Minefield const& field,
                       Vector3f mine_half_extents,
                       MinePlacementGrid grid,
                       MinePlacementGrid& selected_grid) -> bool {
    auto const variant_count{field.shape == MinefieldShape::Sphere ? 8U : 1U};
    std::uint64_t largest_candidate_count{};
    selected_grid = grid;
    for (unsigned axis_mask{}; axis_mask < variant_count; ++axis_mask) {
        auto adjusted_grid{grid};
        for (std::size_t axis{}; axis < 3; ++axis) {
            if ((axis_mask & (1U << axis)) != 0) {
                --adjusted_grid.positions_per_axis[axis];
            }
        }
        auto const count{
            collect_candidate_positions(field, mine_half_extents, adjusted_grid, nullptr)};
        if (count >= field.count) {
            selected_grid = adjusted_grid;
            return true;
        }
        if (count > largest_candidate_count) {
            largest_candidate_count = count;
            selected_grid = adjusted_grid;
        }
    }
    return false;
}
}

auto append_minefield_positions(Minefield const& field,
                                settings::MeshBounds const& mine,
                                VirtualArray<Vector3f>& positions) noexcept -> std::uint32_t {
    auto const radius{field.radius};
    auto const field_half_extents{field.shape == MinefieldShape::Sphere
                                      ? Vector3f{radius, radius, radius}
                                      : field.half_extents};
    auto const mine_half_extents{mine.half_extents};
    auto const placement_half_extents{field_half_extents - mine_half_extents};
    if (field.count == 0 || placement_half_extents.x() < 0 || placement_half_extents.y() < 0 ||
        placement_half_extents.z() < 0 || mine_half_extents.x() <= 0 ||
        mine_half_extents.y() <= 0 || mine_half_extents.z() <= 0) {
        return 0;
    }

    // Touching boxes count as overlaps. Leave one centimetre between neighbours.
    auto const minimum_spacing{mine_half_extents * 2.f + Vector3f{1.f, 1.f, 1.f}};
    MinePlacementGrid selected_grid;
    float lower_spacing{};
    auto upper_spacing{
        2.f * std::max({field_half_extents.x(), field_half_extents.y(), field_half_extents.z()}) +
        1.f};
    for (int iteration{}; iteration < 24; ++iteration) {
        auto const requested_spacing{(lower_spacing + upper_spacing) * 0.5f};
        auto const grid{make_grid(placement_half_extents, minimum_spacing, requested_spacing)};
        MinePlacementGrid fitting_grid;
        if (find_fitting_grid(field, mine_half_extents, grid, fitting_grid)) {
            lower_spacing = requested_spacing;
            selected_grid = fitting_grid;
        } else {
            upper_spacing = requested_spacing;
        }
    }

    if (lower_spacing == 0.f) {
        find_fitting_grid(field,
                          mine_half_extents,
                          make_grid(placement_half_extents, minimum_spacing, 0.f),
                          selected_grid);
    }
    auto const first{positions.size()};
    auto const total{
        collect_candidate_positions(field, mine_half_extents, selected_grid, &positions)};
    auto const candidates{positions.size() - first};
    auto const placement_count{std::min(field.count, candidates)};
    for (std::uint32_t i{}; i < placement_count; ++i) {
        auto const source_index{(i * total + total / 2) / placement_count};
        positions[first + i] = field.position +
                               positions[first + static_cast<std::uint32_t>(source_index)] -
                               mine.centre;
    }
    positions.remove_suffix(candidates - placement_count);
    return placement_count;
}
}
