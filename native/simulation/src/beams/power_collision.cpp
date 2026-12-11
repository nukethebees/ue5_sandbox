#include <ioj/sim/beams/power_collision.h>

#include <ioj/sim/beam_segment.h>
#include <ioj/sim/beams/energy_beams.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/infrastructure/economy_settings.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/profiling.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

namespace ioj::sim::beams {
namespace power_collision_detail {
auto distance_squared(BeamSegment const& beam, Vector3f lower, Vector3f upper) -> float {
    auto const delta{beam.end - beam.start};
    std::array<float, 8> cuts{0.f, 1.f};
    std::size_t count{2};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (delta[axis] != 0.f) {
            for (float const face : {lower[axis], upper[axis]}) {
                auto const crossing{(face - beam.start[axis]) / delta[axis]};
                if (crossing > 0.f && crossing < 1.f) {
                    cuts[count++] = crossing;
                }
            }
        }
    }
    std::sort(cuts.begin(), cuts.begin() + static_cast<std::ptrdiff_t>(count));

    // Between successive box faces the squared distance to the box is quadratic.
    auto distance{std::numeric_limits<float>::max()};
    for (std::size_t i{1}; i < count; ++i) {
        auto const sample{beam.start + delta * ((cuts[i - 1] + cuts[i]) * .5f)};
        float linear{};
        float quadratic{};
        for (std::size_t axis{}; axis < 3; ++axis) {
            auto const nearest{std::clamp(sample[axis], lower[axis], upper[axis])};
            if (sample[axis] != nearest) {
                linear += delta[axis] * (beam.start[axis] - nearest);
                quadratic += delta[axis] * delta[axis];
            }
        }
        auto const t{quadratic > 0.f ? std::clamp(-linear / quadratic, cuts[i - 1], cuts[i])
                                     : cuts[i - 1]};
        auto const point{beam.start + delta * t};
        distance = std::min(distance, size_squared(point - clamped(point, lower, upper)));
    }
    return distance;
}

auto crosses_link(BeamSegment const& beam, WorldAABB const& before, WorldAABB const& after)
    -> bool {
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (std::min(before.min[axis], after.min[axis]) >
                std::max(beam.start[axis], beam.end[axis]) + beam.radius ||
            std::max(before.max[axis], after.max[axis]) <
                std::min(beam.start[axis], beam.end[axis]) - beam.radius) {
            return false;
        }
    }
    auto const radius_squared{beam.radius * beam.radius};
    if (distance_squared(beam, after.min, after.max) <= radius_squared) {
        return true;
    }
    if (before.min == after.min && before.max == after.max) {
        return false;
    }
    if (distance_squared(beam, before.min, before.max) <= radius_squared) {
        return true;
    }

    // Distance from the cable to a linearly swept box is convex in tick time.
    auto const min_delta{after.min - before.min};
    auto const max_delta{after.max - before.max};
    auto const distance_at = [&](float t) {
        return distance_squared(beam, before.min + min_delta * t, before.max + max_delta * t);
    };
    float lower{};
    float upper{1.f};
    for (int step{}; step < 32; ++step) {
        float const a{lower + (upper - lower) / 3.f};
        float const b{upper - (upper - lower) / 3.f};
        auto const a_distance{distance_at(a)};
        auto const b_distance{distance_at(b)};
        if (std::min(a_distance, b_distance) <= radius_squared) {
            return true;
        }
        if (a_distance < b_distance) {
            upper = b;
        } else {
            lower = a;
        }
    }
    return distance_at((lower + upper) * .5f) <= radius_squared;
}
}

PowerCollision::PowerCollision(EconomySettings const& settings, std::pmr::memory_resource& memory)
    : damage_per_check_{settings.link_damage_per_tick}
    , interval_{settings.power_link_check_interval_ticks}
    , starting_bounds_{make_enum_array<EntityType>(
          [&memory] { return std::pmr::vector<WorldAABB>{&memory}; })} {}

void PowerCollision::capture_starting_bounds(LevelReadAccess level,
                                             SpatialQueryManager const& spatial,
                                             EntityTypeSizes const& previously_issued) {
    if (damage_per_check_ == 0) {
        return;
    }

    auto const& issued{level.entity_ledger().issued_counts()};
    auto const& tables{level.entity_tables()};
    auto const& local_bounds{spatial.local_entity_bounds()};
    for (auto const type : entity_type_damageable_values) {
        auto& bounds{starting_bounds_[type]};
        auto const end{issued[type]};
        bounds.resize(end);
        auto const first_spawn{previously_issued[type]};
        if (first_spawn == end) {
            continue;
        }

        // The published grid predates Preparation spawns. Their sweep begins at the spawn
        // transform.
        auto const locations{tables.locations.const_view(type)};
        auto const orientations{tables.orientations.const_view(type)};
        auto const handles{tables.lookups.for_type(type).entries()};
        auto const infrastructure{level.infrastructure().rows(type)};
        for (auto index{first_spawn}; index < end; ++index) {
            EntityId const id{index, type};
            auto const node_mode{type == EntityType::PowerNode
                                     ? infrastructure[handles[index].index()].power_node_mode
                                     : PowerNodeMode::Generator};
            auto const building_mode{
                type == EntityType::ResourceBuilding
                    ? infrastructure[handles[index].index()].resource_building_mode
                    : ResourceBuildingMode::Consumer};
            bounds[index] = collision::make_entity_world_bounds(
                local_bounds, type, locations[id], orientations[id], node_mode, building_mode);
        }
    }

    auto const hulls{spatial.entity_collision_bounds()};
    auto const victims{hulls.entity_ids()};
    auto const minima{hulls.view_min_points().resolve()};
    auto const maxima{hulls.view_max_points().resolve()};
    for (std::uint32_t row{}; row < hulls.num(); ++row) {
        auto const id{victims[row]};
        if (is_damageable(id.entity_type())) {
            starting_bounds_[id.entity_type()][id.index()] = {minima[row], maxima[row]};
        }
    }
}

void PowerCollision::damage_links(EnergyBeams const& beams,
                                  SpatialQueryManager const& spatial,
                                  SimTick tick,
                                  DamageQueue& damage,
                                  std::pmr::memory_resource& scratch) const {
    if (damage_per_check_ == 0) {
        return;
    }

    SANDBOX_PROFILE_SCOPE("EnergyBeams::damage_power_links");
    auto const links{beams.rows()};
    auto const ids{links.ids()};
    auto const styles{links.styles()};
    auto const sources{links.sources()};
    auto const targets{links.targets()};
    auto const radii{links.radii()};
    auto const starts{links.view_starts().resolve()};
    auto const ends{links.view_ends().resolve()};
    auto const hulls{spatial.entity_collision_bounds()};
    auto const victims{hulls.entity_ids()};
    auto const minima{hulls.view_min_points().resolve()};
    auto const maxima{hulls.view_max_points().resolve()};

    auto const group{tick.value() % interval_};
    auto const count{links.num()};
    auto const victim_count{hulls.num()};
    std::pmr::vector<std::uint32_t> candidates{&scratch};
    Vector3f motion_padding{};
    bool measured_motion{};
    for (std::uint32_t i{}; i < count; ++i) {
        if ((styles[i] != BeamStyle::Power && styles[i] != BeamStyle::TurretSupply) ||
            ids[i].value() % interval_ != group) {
            continue;
        }

        auto const source{sources[i]};
        auto const destination{targets[i]};
        BeamSegment const beam{starts[i], ends[i], {}, radii[i]};
        if (!measured_motion) {
            // The grid holds end-of-tick boxes. Include boxes that crossed and left the cable.
            for (std::uint32_t row{}; row < victim_count; ++row) {
                auto const victim{victims[row]};
                if (is_damageable(victim.entity_type())) {
                    auto const& before{starting_bounds_[victim.entity_type()][victim.index()]};
                    motion_padding = component_max(motion_padding,
                                                   component_max(abs(minima[row] - before.min),
                                                                 abs(maxima[row] - before.max)));
                }
            }
            measured_motion = true;
        }
        auto const padding{motion_padding + Vector3f{beam.radius, beam.radius, beam.radius}};
        spatial.collect_hull_candidates({component_min(beam.start, beam.end) - padding,
                                         component_max(beam.start, beam.end) + padding},
                                        candidates);
        // Node-to-node damage credit follows stable ID order across power flow changes.
        auto const instigator{destination.entity_type() == EntityType::PowerNode
                                  ? std::min(source, destination)
                                  : source};
        for (auto const row : candidates) {
            auto const victim{victims[row]};
            if (victim != source && victim != destination && is_damageable(victim.entity_type()) &&
                power_collision_detail::crosses_link(
                    beam,
                    starting_bounds_[victim.entity_type()][victim.index()],
                    {minima[row], maxima[row]})) {
                damage.add(victim, damage_per_check_, instigator);
            }
        }
    }
}
}
