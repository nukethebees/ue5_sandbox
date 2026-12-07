#include <ioj/sim/infrastructure/economy.h>

#include "power_kernels.h"
#include <ioj/column_math.h>
#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/quaternion.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <ioj/sim/infrastructure/resource_building_mode.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/sim/turrets/sim.h>
#include <ioj/vector_value_math.h>

#include <hwy/targets.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <limits>
#include <optional>

namespace ioj::sim {
namespace economy_detail {
auto word_count(std::size_t slots) -> std::size_t {
    return ((slots + 255) / 256) * 4;
}
auto contains(std::span<std::uint64_t const> words, std::size_t slot) -> bool {
    return slot / 64 < words.size() && (words[slot / 64] & (std::uint64_t{1} << (slot % 64))) != 0;
}
void set(std::span<std::uint64_t> words, std::size_t slot) {
    words[slot / 64] |= std::uint64_t{1} << (slot % 64);
}
auto use_avx2() -> bool {
    static bool const available{(hwy::SupportedTargets() & HWY_AVX2) != 0};
    return available;
}
// Rows are padded to four words so propagation has no partial vector at the tail.
void include_neighbours(std::uint64_t* visited,
                        std::uint64_t* pending,
                        std::uint64_t const* adjacent,
                        std::size_t words) {
    if (use_avx2()) {
        include_neighbours_avx2(visited, pending, adjacent, words);
        return;
    }
    for (std::size_t i{}; i < words; ++i) {
        pending[i] |= adjacent[i] & ~visited[i];
        visited[i] |= adjacent[i];
    }
}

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

auto deposit_clearance(settings::EntityGeometry const& geometry) -> double {
    auto const bound_radius = [](settings::MeshBounds const& bounds) {
        return size(bounds.centre) + size(bounds.half_extents);
    };
    return bound_radius(geometry.resource_deposit) + bound_radius(geometry.transport) + 1.;
}
}

auto deposit_collection_radius(float configured_radius, settings::EntityGeometry const& geometry)
    -> double {
    return std::max<double>(configured_radius, economy_detail::deposit_clearance(geometry));
}

Economy::Economy(EconomySettings const& config,
                 settings::EntityGeometry const& geometry,
                 std::pmr::memory_resource& memory)
    : settings_{config}
    , generator_sockets_{Vector3f{geometry.generator_power_in_socket.location},
                         Vector3f{geometry.generator_power_out_socket.location}}
    , relay_sockets_{Vector3f{geometry.relay_power_in_socket.location},
                     Vector3f{geometry.relay_power_out_socket.location}}
    , dock_{Vector3f{geometry.resource_building_dock_socket.location}}
    , deposit_clearance_{economy_detail::deposit_clearance(geometry)}
    , collection_radius_{deposit_collection_radius(config.deposit_collection_radius, geometry)}
    , links_{&memory}
    , beams_{&memory}
    , supplied_counts_{&memory}
    , powered_{make_enum_array<EntityType>(
          [&memory] { return std::pmr::vector<std::uint64_t>{&memory}; })}
    , previous_turrets_{&memory}
    , changed_turrets_{&memory}
    , starting_bounds_{make_enum_array<EntityType>(
          [&memory] { return std::pmr::vector<WorldAABB>{&memory}; })}
    , production_elapsed_{&memory}
    , stored_quantities_{&memory}
    , deposits_{&memory}
    , waiting_haulers_{&memory}
    , docks_{&memory}
    , consumers_{make_enum_array<Team, ResourceType>(
          [&memory] { return std::pmr::vector<EntityId>{&memory}; })}
    , matched_producers_{make_enum_array<Team>(
          [&memory] { return std::pmr::vector<TradeSource>{&memory}; })}
    , routes_{&memory}
    , working_routes_{&memory}
    , adjacency_{&memory}
    , reached_{&memory}
    , frontier_{&memory}
    , pending_{&memory}
    , generator_hops_{&memory}
    , node_inputs_{&memory}
    , node_outputs_{&memory} {
    sockets_[EntityType::Turret] = Vector3f{geometry.turret_power_socket.location};
    sockets_[EntityType::MissilePlatform] =
        Vector3f{geometry.missile_platform_power_socket.location};
    sockets_[EntityType::PointsFactory] = Vector3f{geometry.points_factory_power_socket.location};
    sockets_[EntityType::ResourceBuilding] =
        Vector3f{geometry.resource_building_power_socket.location};
}

auto Economy::powered(EntityId entity) const -> bool {
    auto const& flags{powered_[entity.entity_type()]};
    return economy_detail::contains(flags, entity.index());
}
auto Economy::turret_power_changed(EntityId turret) const -> bool {
    assert(turret.entity_type() == EntityType::Turret);
    return economy_detail::contains(changed_turrets_, turret.index());
}
auto Economy::generator_hops(EntityId node) const -> std::uint32_t {
    assert(node.entity_type() == EntityType::PowerNode && powered(node));
    return generator_hops_[node.index()];
}

auto Economy::stored_quantity(EntityId building) const -> std::uint32_t {
    assert(building.entity_type() == EntityType::ResourceBuilding);
    return stored_quantities_[building.index()];
}

auto Economy::resource_totals(InfrastructureEntities const& infrastructure) const
    -> ResourceTotals {
    ResourceTotals totals{};
    for (auto const& building : infrastructure.rows(EntityType::ResourceBuilding)) {
        totals[building.team, building.resource_type] += stored_quantity(building.id);
    }
    return totals;
}

auto Economy::transit_totals(InfrastructureEntities const& infrastructure) const -> ResourceTotals {
    ResourceTotals totals{};
    for (auto const& ship : infrastructure.rows(EntityType::Transport)) {
        if (cargo_source(ship.id).is_valid()) {
            ++totals[ship.team, cargo_type(ship.id)];
        }
    }
    return totals;
}

auto Economy::cargo_source(EntityId hauler) const -> EntityId {
    assert(hauler.entity_type() == EntityType::Transport);
    return routes_[hauler.index()].cargo_source;
}

auto Economy::cargo_type(EntityId hauler) const -> ResourceType {
    assert(cargo_source(hauler).is_valid());
    return routes_[hauler.index()].cargo_type;
}

auto Economy::shipment_value(EntityId hauler) const -> TeamPoints {
    auto const source{cargo_source(hauler)};
    if (!source.is_valid()) {
        return 0;
    }
    return source.entity_type() == EntityType::ResourceDeposit ? settings_.deposit_delivery_points
                                                               : settings_.delivery_points;
}

auto Economy::transport_destination(EntityId hauler, Vector3d origin) const
    -> std::optional<TransportDestination> {
    assert(hauler.entity_type() == EntityType::Transport);
    if (hauler.index() >= routes_.size()) {
        return std::nullopt;
    }

    auto const& route{routes_[hauler.index()]};
    auto const target{route.cargo_source.is_valid() ? route.consumer : route.producer};
    if (!target.is_valid()) {
        return std::nullopt;
    }
    if (target.entity_type() == EntityType::ResourceDeposit) {
        return TransportDestination{target,
                                    deposit_approach(deposits_[target.index()].position, origin)};
    }

    auto const dock{docks_[target.index()].position};
    if (route.cargo_source.is_valid() &&
        route.cargo_source.entity_type() == EntityType::ResourceDeposit) {
        auto const centre{deposits_[route.cargo_source.index()].position};
        auto const outward{origin - centre};
        auto const to_dock{dock - origin};
        auto const dist{size(to_dock)};
        if (dist > settings_.transfer_range) {
            auto const direction{to_dock / dist};
            auto const nearest{
                std::clamp(-dot(outward, direction), 0., dist - settings_.transfer_range)};
            if (nearest > 0. && size_squared(outward + direction * nearest) <
                                    deposit_clearance_ * deposit_clearance_) {
                // Follow a tangent until the line to the delivery dock clears the source hull.
                auto const radial{normalized(outward)};
                auto tangent{direction - radial * dot(direction, radial)};
                if (size_squared(tangent) < 1.e-8) {
                    tangent = cross(radial,
                                    std::abs(radial.z()) < .9 ? Vector3d{0., 0., 1.}
                                                              : Vector3d{1., 0., 0.});
                }
                return TransportDestination{target,
                                            origin + normalized(tangent) * deposit_clearance_};
            }
        }
    }
    return TransportDestination{target, dock, settings_.transfer_range};
}

auto Economy::deposit_stock(EntityId deposit) const -> std::uint32_t {
    assert(deposit.entity_type() == EntityType::ResourceDeposit);
    return deposits_[deposit.index()].stock;
}

auto Economy::deposit_refill_seconds(EntityId deposit) const -> double {
    if (deposit_stock(deposit) >= settings_.deposit_capacity) {
        return 0.;
    }
    return settings_.deposit_refill_period - deposits_[deposit.index()].elapsed;
}

void Economy::connect(
    EntityId source, EntityId destination, Team team, Vector3f start, Vector3f end) {
    links_.push_back({source, destination});
    auto const type{destination.entity_type()};
    auto const radius{type == EntityType::Turret || type == EntityType::MissilePlatform
                          ? settings_.turret_link_radius
                          : settings_.link_radius};
    beams_.push_back({start, end, team, radius});
}

void Economy::prepare(LevelReadAccess level, SpatialQueryManager const& spatial) {
    auto const& issued{level.entity_ledger().issued_counts()};
    bool changed{};
    bool buildings_changed{};
    for (auto type : {EntityType::PowerNode,
                      EntityType::Turret,
                      EntityType::MissilePlatform,
                      EntityType::PointsFactory,
                      EntityType::ResourceBuilding}) {
        auto const live{type == EntityType::Turret ? level.turrets().num_instances()
                                                   : level.infrastructure().rows(type).size()};
        auto const type_changed{graph_issued_[type] != issued[type] || graph_live_[type] != live};
        changed |= type_changed;
        buildings_changed |=
            type_changed && (type == EntityType::PowerNode || type == EntityType::ResourceBuilding);
        graph_issued_[type] = issued[type];
        graph_live_[type] = static_cast<std::uint32_t>(live);
    }
    if (changed) {
        rebuild_power(level);
    }

    if (buildings_changed || deposits_.size() != issued[EntityType::ResourceDeposit]) {
        buildings_changed = true;
        deposits_.resize(issued[EntityType::ResourceDeposit]);
        stored_quantities_.resize(issued[EntityType::ResourceBuilding]);
        match_buildings(level);
    }

    auto const transports{level.infrastructure().rows(EntityType::Transport).size()};
    if (buildings_changed || routes_.size() != issued[EntityType::Transport] ||
        graph_live_[EntityType::Transport] != transports || allocation_ == Allocation::Requested) {
        allocate_transports(level);
        graph_live_[EntityType::Transport] = static_cast<std::uint32_t>(transports);
    }

    if (links_.empty() || settings_.link_damage_per_tick == 0) {
        return;
    }

    for (auto type : entity_type_damageable_values) {
        starting_bounds_[type].resize(issued[type]);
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

void Economy::propagate_power(std::span<EntityId const> nodes) {
    auto const words{reached_.size()};
    frontier_ = reached_;
    pending_.assign(words, 0);

    std::uint32_t hops{};
    while (std::ranges::any_of(frontier_, [](auto mask) { return mask != 0; })) {
        for (std::size_t i{}; i < words; ++i) {
            auto mask{frontier_[i]};
            while (mask != 0) {
                auto const row{i * 64 + static_cast<std::size_t>(std::countr_zero(mask))};
                mask &= mask - 1;
                generator_hops_[nodes[row].index()] = hops;
                economy_detail::include_neighbours(
                    reached_.data(), pending_.data(), adjacency_.data() + row * words, words);
            }
        }

        frontier_.swap(pending_);
        std::ranges::fill(pending_, 0);
        ++hops;
    }
}

void Economy::rebuild_power(LevelReadAccess level) {
    links_.clear();
    beams_.clear();
    auto const& storage{level.infrastructure()};
    auto const& issued{level.entity_ledger().issued_counts()};
    auto const& tables{level.entity_tables()};
    auto const nodes{storage.rows(EntityType::PowerNode)};
    auto const count{nodes.size()};
    auto const words{economy_detail::word_count(count)};
    adjacency_.assign(count * words, 0);
    reached_.assign(words, 0);
    generator_hops_.resize(issued[EntityType::PowerNode]);
    node_inputs_.resize(count);
    node_outputs_.resize(count);
    supplied_counts_.assign(issued[EntityType::PowerNode], 0);
    previous_turrets_.swap(powered_[EntityType::Turret]);
    for (auto type : {EntityType::PowerNode,
                      EntityType::Turret,
                      EntityType::MissilePlatform,
                      EntityType::PointsFactory,
                      EntityType::ResourceBuilding}) {
        powered_[type].assign(economy_detail::word_count(issued[type]), 0);
    }

    EnumArray<float, PowerNodeMode> range_squared;
    for (auto mode : EnumTraits<PowerNodeMode>::values) {
        auto const range{settings_.connection_range(mode)};
        range_squared[mode] = range * range;
    }

    auto const node_locations{tables.locations.const_view(EntityType::PowerNode)};
    auto const node_orientations{tables.orientations.const_view(EntityType::PowerNode)};
    for (std::size_t i{}; i < count; ++i) {
        auto const& node{nodes[i]};
        auto const is_generator{node.power_node_mode == PowerNodeMode::Generator};
        auto const sockets{is_generator ? generator_sockets_ : relay_sockets_};
        auto const location{node_locations[node.id]};
        auto const orientation{node_orientations[node.id]};
        node_inputs_[i] = Vector3f{location + rotate_vector(orientation, Vector3d{sockets.in})};
        node_outputs_[i] = Vector3f{location + rotate_vector(orientation, Vector3d{sockets.out})};
        if (is_generator) {
            economy_detail::set(reached_, i);
        }

        for (std::size_t j{}; j < i; ++j) {
            auto const& peer{nodes[j]};
            if (node.team != peer.team) {
                continue;
            }

            if (size_squared(node_outputs_[i] - node_inputs_[j]) <=
                range_squared[node.power_node_mode]) {
                adjacency_[i * words + j / 64] |= std::uint64_t{1} << (j % 64);
            }
            if (size_squared(node_outputs_[j] - node_inputs_[i]) <=
                range_squared[peer.power_node_mode]) {
                adjacency_[j * words + i / 64] |= std::uint64_t{1} << (i % 64);
            }
        }
    }

    propagate_power(storage.ids(EntityType::PowerNode));

    for (std::size_t i{}; i < count; ++i) {
        if (!economy_detail::contains(reached_, i)) {
            continue;
        }
        auto const& node{nodes[i]};
        auto const hops{generator_hops_[node.id.index()]};
        economy_detail::set(powered_[EntityType::PowerNode], node.id.index());
        for (std::size_t j{}; j < i; ++j) {
            if (!economy_detail::contains(reached_, j)) {
                continue;
            }

            auto const sends{(adjacency_[i * words + j / 64] & (std::uint64_t{1} << (j % 64))) !=
                             0};
            auto const receives{(adjacency_[j * words + i / 64] & (std::uint64_t{1} << (i % 64))) !=
                                0};
            if (!sends && !receives) {
                continue;
            }

            auto const peer_hops{generator_hops_[nodes[j].id.index()]};
            auto const peer_supplies{receives && (!sends || peer_hops < hops ||
                                                  (peer_hops == hops && nodes[j].id < node.id))};
            auto const source{peer_supplies ? j : i};
            auto const destination{peer_supplies ? i : j};
            connect(nodes[source].id,
                    nodes[destination].id,
                    node.team,
                    node_outputs_[source],
                    node_inputs_[destination]);
        }
    }

    auto const supply = [&](EntityId id, Team team, Quaternion4d rotation, Vector3d location) {
        auto const end{
            Vector3f{location + rotate_vector(rotation, Vector3d{sockets_[id.entity_type()]})}};
        std::size_t nearest{count};
        auto best_distance{std::numeric_limits<float>::infinity()};
        for (std::size_t i{}; i < count; ++i) {
            auto const& node{nodes[i]};
            if (node.team != team || !powered(node.id)) {
                continue;
            }
            auto const distance{size_squared(end - node_outputs_[i])};
            if (distance <= range_squared[node.power_node_mode] &&
                (nearest == count || distance < best_distance ||
                 (distance == best_distance && node.id < nodes[nearest].id))) {
                nearest = i;
                best_distance = distance;
            }
        }
        if (nearest < count) {
            ++supplied_counts_[nodes[nearest].id.index()];
            economy_detail::set(powered_[id.entity_type()], id.index());
            connect(nodes[nearest].id, id, team, node_outputs_[nearest], end);
        }
    };
    for (auto type : {EntityType::PointsFactory, EntityType::ResourceBuilding}) {
        auto const positions{tables.locations.const_view(type)};
        auto const orientations{tables.orientations.const_view(type)};
        for (auto const& entity : storage.rows(type)) {
            supply(entity.id, entity.team, orientations[entity.id], positions[entity.id]);
        }
    }
    network_link_count_ = beams_.size();
    auto const platform_positions{tables.locations.const_view(EntityType::MissilePlatform)};
    for (auto const& entity : storage.rows(EntityType::MissilePlatform)) {
        supply(entity.id,
               entity.team,
               Quaternion4d{to_quaternion(entity.rotation)},
               platform_positions[entity.id]);
    }
    auto const turrets{level.turrets().get_entities()};
    auto const ids{turrets.entity_ids()};
    auto const teams{turrets.teams()};
    auto const rotations{tables.orientations.const_view(EntityType::Turret)};
    auto const locations{tables.locations.const_view(EntityType::Turret)};
    for (std::uint32_t row{}; row < turrets.num(); ++row) {
        supply(ids[row], teams[row], rotations[ids[row]], locations[ids[row]]);
    }

    auto const& current{powered_[EntityType::Turret]};
    auto const turret_words{current.size()};
    previous_turrets_.resize(turret_words);
    changed_turrets_.resize(turret_words);
    if (economy_detail::use_avx2()) {
        economy_detail::changed_turrets_avx2(
            changed_turrets_.data(), previous_turrets_.data(), current.data(), turret_words);
    } else {
        for (std::size_t i{}; i < turret_words; ++i) {
            changed_turrets_[i] = previous_turrets_[i] ^ current[i];
        }
    }
}

auto Economy::nearest_consumer(Team team, ResourceType resource, Vector3d origin) const
    -> EntityId {
    EntityId nearest{};
    auto best{std::numeric_limits<double>::infinity()};
    for (auto const id : consumers_[team, resource]) {
        auto const squared{size_squared(docks_[id.index()].position - origin)};
        if (squared < best || (squared == best && id < nearest)) {
            nearest = id;
            best = squared;
        }
    }
    return nearest;
}

void Economy::match_buildings(LevelReadAccess level) {
    for (auto& group : consumers_) {
        group.clear();
    }
    for (auto& group : matched_producers_) {
        group.clear();
    }

    docks_.assign(level.entity_ledger().issued_counts()[EntityType::ResourceBuilding], {});
    auto const& tables{level.entity_tables()};
    auto const buildings{level.infrastructure().rows(EntityType::ResourceBuilding)};
    auto const positions{tables.locations.const_view(EntityType::ResourceBuilding)};
    auto const orientations{tables.orientations.const_view(EntityType::ResourceBuilding)};
    for (auto const& building : buildings) {
        auto const id{building.id};
        if (!powered(id)) {
            continue;
        }

        auto& dock{docks_[id.index()]};
        dock.position = positions[id] + rotate_vector(orientations[id], Vector3d{dock_});
        dock.resource_type = building.resource_type;
        if (building.resource_building_mode == ResourceBuildingMode::Consumer) {
            consumers_[building.team, building.resource_type].push_back(id);
        }
    }

    auto add_source = [&](EntityId source, ResourceType resource, Vector3d position, Team team) {
        auto const consumer{nearest_consumer(team, resource, position)};
        if (consumer.is_valid()) {
            auto const distance{size(docks_[consumer.index()].position - position)};
            auto const pickup_range{source.entity_type() == EntityType::ResourceDeposit
                                        ? collection_radius_
                                        : settings_.transfer_range};
            auto const round_trip{2. *
                                  std::max(0., distance - pickup_range - settings_.transfer_range)};
            matched_producers_[team].push_back(
                {source, consumer, position, static_cast<float>(round_trip)});
        }
    };
    for (auto const& building : buildings) {
        if (building.resource_building_mode == ResourceBuildingMode::Producer &&
            powered(building.id)) {
            add_source(building.id,
                       building.resource_type,
                       docks_[building.id.index()].position,
                       building.team);
        }
    }

    auto const deposit_positions{tables.locations.const_view(EntityType::ResourceDeposit)};
    for (auto const& deposit : level.infrastructure().rows(EntityType::ResourceDeposit)) {
        deposits_[deposit.id.index()].position = deposit_positions[deposit.id];
        for (auto const team : EnumTraits<Team>::values) {
            add_source(deposit.id, deposit.resource_type, deposit_positions[deposit.id], team);
        }
    }
    for (auto& producers : matched_producers_) {
        std::ranges::sort(producers, [](TradeSource const& a, TradeSource const& b) {
            if (a.id.entity_type() != b.id.entity_type()) {
                return a.id.entity_type() == EntityType::ResourceDeposit;
            }
            return a.round_trip_distance == b.round_trip_distance
                     ? a.id < b.id
                     : a.round_trip_distance < b.round_trip_distance;
        });
    }
}

auto Economy::deposit_approach(Vector3d centre, Vector3d origin) const -> Vector3d {
    auto const offset{origin - centre};
    auto const distance{size(offset)};
    if (distance >= deposit_clearance_ && distance <= collection_radius_) {
        return origin;
    }
    auto const direction{distance > 0. ? offset / distance : Vector3d{1., 0., 0.}};
    return centre + direction * std::clamp(distance, deposit_clearance_, collection_radius_);
}

void Economy::allocate_transports(LevelReadAccess level) {
    routes_.resize(level.entity_ledger().issued_counts()[EntityType::Transport]);
    working_routes_.clear();
    allocation_ = Allocation::Current;

    auto const transports{level.infrastructure().rows(EntityType::Transport)};
    auto const origins{level.entity_tables().locations.const_view(EntityType::Transport)};
    auto const can_work = [&](Route const& route, Team team) {
        return !route.cargo_source.is_valid() || !consumers_[team, route.cargo_type].empty();
    };
    TeamArray<std::size_t> haulers{};
    for (auto const& ship : transports) {
        if (can_work(routes_[ship.id.index()], ship.team)) {
            ++haulers[ship.team];
        }
    }

    for (auto const team : EnumTraits<Team>::values) {
        auto& sources{matched_producers_[team]};
        auto const covered{std::min(sources.size(), haulers[team])};
        for (std::size_t i{}; i < sources.size(); ++i) {
            sources[i].open_assignments = i < covered ? 1 : 0;
        }
        if (!sources.empty()) {
            auto shortest{std::ranges::min_element(sources, {}, &TradeSource::round_trip_distance)};
            shortest->open_assignments += haulers[team] - covered;
        }
    }

    // Keep an operating circuit through changes elsewhere in the power network.
    for (auto const& ship : transports) {
        auto& route{routes_[ship.id.index()]};
        auto& sources{matched_producers_[ship.team]};
        auto source{std::ranges::find(sources, route.producer, &TradeSource::id)};
        if (source != sources.end() && can_work(route, ship.team) && source->open_assignments > 0) {
            --source->open_assignments;
        } else {
            route.producer = {};
            route.arrival = 0;
        }
    }

    // Assign the nearest free hauler to each uncovered source. Shared deposits go first.
    for (auto const team : EnumTraits<Team>::values) {
        for (auto& source : matched_producers_[team]) {
            while (source.open_assignments > 0) {
                auto best{std::numeric_limits<double>::infinity()};
                EntityId nearest{};
                for (auto const& ship : transports) {
                    auto const& route{routes_[ship.id.index()]};
                    if (ship.team != team || route.producer.is_valid() || !can_work(route, team)) {
                        continue;
                    }
                    auto const distance{size_squared(source.position - origins[ship.id])};
                    if (distance < best || (distance == best && ship.id < nearest)) {
                        best = distance;
                        nearest = ship.id;
                    }
                }
                assert(nearest.is_valid());
                routes_[nearest.index()].producer = source.id;
                --source.open_assignments;
            }
        }
    }

    for (auto const& ship : transports) {
        auto& route{routes_[ship.id.index()]};
        if (route.producer.is_valid()) {
            auto const& sources{matched_producers_[ship.team]};
            auto const& source{*std::ranges::find(sources, route.producer, &TradeSource::id)};
            auto const& receiver{docks_[source.consumer.index()]};
            route.pickup_type = receiver.resource_type;
            auto const origin{origins[ship.id]};
            auto const deposit{source.id.entity_type() == EntityType::ResourceDeposit};
            auto const pickup_position{deposit ? deposit_approach(source.position, origin)
                                               : source.position};
            if (!route.cargo_source.is_valid() || route.cargo_type == route.pickup_type) {
                route.consumer = source.consumer;
                if (settings_.transport_speed == 0.f) {
                    auto const range{settings_.transfer_range + 0.0001};
                    auto const pickup_range{deposit ? 0.0001 : range};
                    if (size_squared(origin - pickup_position) > pickup_range * pickup_range ||
                        size_squared(origin - receiver.position) > range * range) {
                        continue;
                    }
                }
                working_routes_.push_back({ship.id,
                                           source.id,
                                           source.consumer,
                                           source.round_trip_distance,
                                           pickup_position});
                continue;
            }
        }

        if (!route.cargo_source.is_valid()) {
            route.consumer = {};
        } else if (!route.consumer.is_valid() || !powered(route.consumer)) {
            route.consumer = nearest_consumer(ship.team, route.cargo_type, origins[ship.id]);
        }
    }
}

void Economy::run_transports(LevelReadAccess level,
                             float dt,
                             EntityTables& tables,
                             TeamArray<TeamPoints>& points) {
    auto const transports{level.infrastructure().rows(EntityType::Transport)};
    auto const origins{tables.locations.const_view(EntityType::Transport)};
    auto const velocities{tables.velocities.view<EntityType::Transport>()};
    waiting_haulers_.clear();
    for (auto const& ship : transports) {
        auto& route{routes_[ship.id.index()]};
        velocities.set(ship.id, {});
        auto const pickup{!route.cargo_source.is_valid()};
        auto const origin{origins[ship.id]};
        auto const destination{transport_destination(ship.id, origin)};
        if (!destination) {
            continue;
        }

        auto const target{destination->entity};
        auto const delta{destination->position - origin};
        auto const distance{size(delta)};
        if (distance > destination->arrival_range + 0.0001) {
            auto const speed{std::min<double>(settings_.transport_speed,
                                              (distance - destination->arrival_range) / dt)};
            velocities.set(ship.id, delta * (speed / distance));
            tables.orientations.plan(
                ship.id, Quaternion4d{to_quaternion(direction_to_rotation(Vector3f{delta}))});
            continue;
        }
        if (pickup && target.entity_type() == EntityType::ResourceDeposit) {
            if (route.arrival == 0) {
                route.arrival =
                    static_cast<std::uint64_t>(level.clock().get_completed_ticks().value()) + 1;
            }
            waiting_haulers_.push_back(ship.id);
        } else if (pickup) {
            points[ship.team] += settings_.pickup_points;
            route.cargo_source = target;
            route.cargo_type = route.pickup_type;
        } else {
            assert(route.cargo_type == docks_[target.index()].resource_type);
            ++stored_quantities_[target.index()];
            ++delivered_totals_[ship.team, route.cargo_type];
            points[ship.team] += shipment_value(ship.id);
            route.cargo_source = {};
            if (!route.producer.is_valid() || route.pickup_type != route.cargo_type) {
                allocation_ = Allocation::Requested;
            }
        }
    }

    std::ranges::sort(waiting_haulers_, [&](EntityId a, EntityId b) {
        auto const first{routes_[a.index()].arrival};
        auto const second{routes_[b.index()].arrival};
        return first == second ? a < b : first < second;
    });
    for (auto const id : waiting_haulers_) {
        auto& route{routes_[id.index()]};
        auto& stock{deposits_[route.producer.index()].stock};
        if (stock > 0) {
            --stock;
            route.cargo_source = route.producer;
            route.cargo_type = route.pickup_type;
            route.arrival = 0;
        }
    }
}

void Economy::act(LevelReadAccess level,
                  float dt,
                  EntityTables& tables,
                  TeamArray<TeamPoints>& points) {
    changed_turrets_.clear();
    production_elapsed_.resize(level.entity_ledger().issued_counts()[EntityType::PointsFactory]);
    for (auto const& factory : level.infrastructure().rows(EntityType::PointsFactory)) {
        if (settings_.production_period > 0.f && powered(factory.id)) {
            auto& elapsed{production_elapsed_[factory.id.index()]};
            elapsed += dt;
            auto const cycles{std::floor(elapsed / settings_.production_period)};
            elapsed -= cycles * settings_.production_period;
            points[factory.team] += static_cast<TeamPoints>(cycles) * settings_.factory_points;
        }
    }
    for (auto& deposit : deposits_) {
        if (deposit.stock < settings_.deposit_capacity) {
            deposit.elapsed += dt;
            auto const refills{std::floor(deposit.elapsed / settings_.deposit_refill_period)};
            if (refills >= settings_.deposit_capacity - deposit.stock) {
                deposit.stock = settings_.deposit_capacity;
                deposit.elapsed = 0.;
            } else {
                deposit.stock += static_cast<std::uint32_t>(refills);
                deposit.elapsed -= refills * settings_.deposit_refill_period;
            }
        }
    }
    run_transports(level, dt, tables, points);
}
void Economy::damage_links(SpatialQueryManager const& spatial, DamageQueue& damage) const {
    if (settings_.link_damage_per_tick == 0 || links_.empty()) {
        return;
    }
    auto const hulls{spatial.entity_collision_bounds()};
    auto const victims{hulls.entity_ids()};
    auto const minima{hulls.view_min_points().resolve()};
    auto const maxima{hulls.view_max_points().resolve()};
    auto const count{links_.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const link{links_[i]};
        // Node-to-node damage credit follows stable ID order across power flow changes.
        auto const instigator{link.destination.entity_type() == EntityType::PowerNode
                                  ? std::min(link.source, link.destination)
                                  : link.source};
        for (std::uint32_t row{}; row < hulls.num(); ++row) {
            auto const victim{victims[row]};
            if (victim != link.source && victim != link.destination &&
                is_damageable(victim.entity_type()) &&
                economy_detail::crosses_link(beams_[i],
                                             starting_bounds_[victim.entity_type()][victim.index()],
                                             {minima[row], maxima[row]})) {
                damage.add(victim, settings_.link_damage_per_tick, instigator);
            }
        }
    }
}
}
