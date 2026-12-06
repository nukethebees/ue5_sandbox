#include "ioj/sim/ordnance/sim.h"

#include <ioj/column_math.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/quaternion.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/vector_value_math.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj::sim::ordnance {
auto Sim::missile_active(EntityId const missile) const -> bool {
    return missile.entity_type() == EntityType::Missile && missile.index() < missiles_.size() &&
           missiles_[missile.index()].launcher.is_valid();
}

void Sim::request_detonation(EntityId const missile) {
    if (missile_active(missile)) {
        detonation_requests_.push_back(missile);
    }
}

void Sim::launch_missile([[maybe_unused]] EntityId const missile, MissileLaunch const& launch) {
    assert(missile.entity_type() == EntityType::Missile && missile.index() == missiles_.size());
    assert(launch.launcher.is_valid());
    if (launch.target.is_valid()) {
        missiles_.push_back({launch.launcher, launch.target, {}, settings_.missile_lifetime});
    } else {
        auto const velocity{launch.inherited_velocity +
                            Vector3f{launch.muzzle.forward()} * settings_.player_missile_speed};
        missiles_.push_back({launch.launcher, {}, velocity, settings_.player_missile_lifetime});
    }
}

void Sim::detonate_missile(EntityId const missile, Vector3f const location) {
    auto& flight{missiles_[missile.index()]};
    if (!flight.launcher.is_valid()) {
        return;
    }

    auto const guided{flight.target.is_valid()};
    auto const kind{guided ? BlastKind::Missile : BlastKind::PlayerMissile};
    auto const radius{guided ? settings_.missile_radius : settings_.player_missile_radius};
    auto const damage{guided ? settings_.missile_damage : settings_.player_missile_damage};
    pending_.push_back({{location, radius, kind}, flight.launcher, damage});
    flight = {};
}

void Sim::guide_missiles(std::span<EntityId const> const ids,
                         float const dt,
                         SpatialQueryManager const& spatial,
                         EntityTables& tables,
                         DamageQueue& damage,
                         FrameMemoryResource& scratch) {
    if (ids.empty()) {
        detonation_requests_.clear();
        return;
    }

    Vectors3f starts{scratch};
    Vectors3f ends{scratch};
    TraceHits hits{scratch};
    starts.set_num(1);
    ends.set_num(1);
    hits.set_num(1);
    auto const starts_view{starts.view().resolve()};
    auto const ends_view{ends.view().resolve()};
    auto const hit_view{hits.view()};
    auto const positions{tables.locations.const_view<EntityType::Missile>()};
    auto const orientations{tables.orientations.const_view<EntityType::Missile>()};
    auto const velocities{tables.velocities.view<EntityType::Missile>()};
    auto const healths{tables.health.const_view<EntityType::Missile>()};
    auto const& bounds{spatial.local_entity_bounds()};
    auto const finish_flight = [&](EntityId id, Vector3d position) {
        detonate_missile(id, Vector3f{position});
        damage.add(id, healths.health(id).value(), {});
    };
    for (auto const id : detonation_requests_) {
        if (missile_active(id)) {
            velocities.set(id, {});
            finish_flight(id, positions[id]);
        }
    }
    detonation_requests_.clear();

    for (auto const id : ids) {
        auto& flight{missiles_[id.index()]};
        if (!flight.launcher.is_valid()) {
            continue;
        }

        auto const start{positions[id]};
        auto const step{std::min(static_cast<double>(dt), flight.remaining)};
        Vector3d end{};
        Quaternion4f orientation{};
        bool reached_target{};
        if (auto const target{flight.target}; target.is_valid()) {
            if (!tables.lookups.has_live_handle(target)) {
                velocities.set(id, {});
                finish_flight(id, start);
                continue;
            }

            auto const target_position{tables.locations.const_view(target.entity_type())[target]};
            auto const delta{target_position - start};
            auto const distance{size(delta)};
            auto const direction{safe_normal(delta)};
            auto const travel{std::min(step * settings_.missile_speed, distance)};
            end = start + direction * travel;
            reached_target = travel >= distance;
            orientation = to_quaternion(direction_to_rotation(Vector3f{direction}));
            tables.orientations.plan(id, Quaternion4d{orientation});
        } else {
            end = start + Vector3d{flight.unguided_velocity} * step;
            orientation = Quaternion4f{orientations[id]};
        }

        auto const hull{
            collision::make_entity_world_bounds(bounds, EntityType::Missile, {}, orientation)};
        auto const centre{(hull.max + hull.min) * 0.5f};
        auto const extent{(hull.max - hull.min) * 0.5f};
        starts_view.set(0, Vector3f{start} + centre);
        ends_view.set(0, Vector3f{end} + centre);
        spatial.sweep_closest_aabbs(starts.const_view().resolve(),
                                    ends.const_view().resolve(),
                                    extent,
                                    hit_view,
                                    {&id, 1},
                                    collision::TraceEntityFilter::None,
                                    {&flight.launcher, 1});
        auto const hit{hit_view.hits()[0].value() != 0};
        if (hit) {
            end = Vector3d{vector_at(hit_view.view_locations().resolve(), 0) - centre};
            auto const struck{hit_view.entities()[0]};
            if (struck.entity_type() == EntityType::Mine) {
                contacts_.push_back({struck, flight.launcher});
            }
        }

        velocities.set(id, (end - start) / static_cast<double>(dt));
        flight.remaining -= step;
        if (hit || reached_target || flight.remaining <= 0.) {
            finish_flight(id, end);
        }
    }
}

void Sim::collect_missile_deaths(EntityDeathInfo::CompactConstView const deaths) {
    auto const victims{deaths.victims()};
    auto const positions{deaths.locations()};
    auto const count{deaths.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const id{victims[row]};
        if (id.entity_type() == EntityType::Missile) {
            detonate_missile(id, positions[row]);
        }
    }
}

void Sim::collect_contacts(collision::DetectedOverlapsView const overlaps) {
    auto const collect = [this](std::span<EntityId const> ids) {
        for (auto const id : ids) {
            if (id.entity_type() == EntityType::Mine) {
                contacts_.push_back({id, {}});
            }
        }
    };
    collect(overlaps.entity_entity_overlaps.first_entities());
    collect(overlaps.entity_entity_overlaps.second_entities());
    collect(overlaps.entity_static_overlaps.entities());
}

void Sim::resolve_blasts(SpatialQueryManager const& spatial,
                         EntityTables const& tables,
                         DamageQueue& damage,
                         std::pmr::vector<BlastEvent>& events,
                         std::pmr::vector<EntityId>& detonated_mines,
                         FrameMemoryResource& scratch) {
    auto const mine_count{tables.lookups.for_type(EntityType::Mine).row_count()};
    if (pending_.empty() && contacts_.empty() &&
        (mine_count == 0 || damage.all_events().num() == 0)) {
        return;
    }

    FrameArray<std::uint8_t> triggered{&scratch};
    triggered.set_num(mine_count);
    auto const handles{tables.lookups.for_type(EntityType::Mine).entries()};
    auto const mine_locations{tables.locations.const_view<EntityType::Mine>()};
    auto const trigger_mine = [&](EntityId mine, EntityId instigator) {
        auto const handle{handles[mine.index()]};
        if (!handle.is_valid() || triggered[handle.index()] != 0) {
            return;
        }
        triggered[handle.index()] = 1;
        detonated_mines.push_back(mine);
        pending_.push_back(
            {{Vector3f{mine_locations[mine]}, settings_.mine_radius, BlastKind::Mine},
             instigator,
             settings_.mine_damage});
    };

    if (mine_count > 0) {
        auto const direct{damage.all_events().const_view()};
        auto const recipients{direct.damaged_entities()};
        auto const attackers{direct.instigators()};
        auto const count{direct.num()};
        for (std::uint32_t i{}; i < count; ++i) {
            if (recipients[i].entity_type() == EntityType::Mine) {
                trigger_mine(recipients[i], attackers[i]);
            }
        }
    }

    for (auto const& contact : contacts_) {
        trigger_mine(contact.mine, contact.instigator);
    }
    contacts_.clear();

    auto const bounds{spatial.entity_collision_bounds()};
    auto const ids{bounds.entity_ids()};
    auto const mins{bounds.view_min_points().resolve()};
    auto const maxs{bounds.view_max_points().resolve()};
    auto const hull_count{bounds.num()};
    // Chained mines append to pending_; process each once, including newly appended blasts.
    for (std::size_t next{}; next < pending_.size(); ++next) {
        auto const blast{pending_[next]};
        events.push_back(blast.event);
        auto const origin{blast.event.location};
        auto const radius_squared{blast.event.radius * blast.event.radius};
        auto const amount{blast.damage};
        for (std::uint32_t hull{}; hull < hull_count; ++hull) {
            auto const low{vector_at(mins, hull)};
            auto const high{vector_at(maxs, hull)};
            Vector3f const closest{std::clamp(origin.x(), low.x(), high.x()),
                                   std::clamp(origin.y(), low.y(), high.y()),
                                   std::clamp(origin.z(), low.z(), high.z())};
            if (size_squared(closest - origin) > radius_squared) {
                continue;
            }
            auto const id{ids[hull]};
            if (id.entity_type() == EntityType::Mine) {
                trigger_mine(id, blast.instigator);
            } else if (is_damageable(id.entity_type()) && amount > 0) {
                damage.add(id, amount, blast.instigator);
            }
        }
    }
    pending_.clear();
}
}
