#include "ioj/sim/ordnance/sim.h"

#include <ioj/column_math.h>
#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/collision/spatial_query_manager.h>
#include <ioj/sim/collision/trace_hits.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/vector_value_math.h>
#include <ioj/vectors3f.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj::sim::ordnance {
void Sim::press_bomb(EntityId const player,
                     Transform3d const& muzzle,
                     Vector3f const inherited_velocity) {
    if (bomb_.owner.is_valid()) {
        detonate_bomb();
        return;
    }

    bomb_ = {player,
             Vector3f{muzzle.location},
             inherited_velocity + Vector3f{muzzle.forward()} * settings_.bomb_speed,
             settings_.bomb_fuse};
}

auto Sim::bomb_location() const -> std::optional<Vector3f> {
    if (bomb_.owner.is_valid()) {
        return bomb_.location;
    }
    return std::nullopt;
}

void Sim::detonate_bomb() {
    pending_.push_back(
        {{bomb_.location, settings_.bomb_radius, BlastKind::PlayerBomb}, bomb_.owner});
    bomb_ = {};
}

void Sim::simulate_bomb(float const dt,
                        SpatialQueryManager const& spatial,
                        FrameMemoryResource& scratch) {
    if (!bomb_.owner.is_valid()) {
        return;
    }

    auto const step{std::min(static_cast<double>(dt), bomb_.remaining)};
    auto const end{bomb_.location + bomb_.velocity * static_cast<float>(step)};
    Vectors3f starts{scratch};
    Vectors3f ends{scratch};
    starts.add(bomb_.location);
    ends.add(end);
    TraceHits hits{scratch};
    hits.set_num(1);
    spatial.trace_closest_lines(
        starts.const_view().resolve(), ends.const_view().resolve(), hits.view(), {&bomb_.owner, 1});
    auto const hit{hits.const_view()};
    if (hit.hits()[0].value() != 0) {
        bomb_.location = vector_at(hit.view_locations().resolve(), 0);
        detonate_bomb();
        return;
    }

    bomb_.location = end;
    bomb_.remaining -= step;
    if (bomb_.remaining <= 0.0) {
        detonate_bomb();
    }
}

void Sim::collect_contacts(collision::DetectedOverlapsView const overlaps) {
    auto const collect = [this](std::span<EntityId const> ids) {
        for (auto const id : ids) {
            if (id.entity_type() == EntityType::Mine) {
                contacts_.push_back(id);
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
            {{Vector3f{mine_locations[mine]}, settings_.mine_radius, BlastKind::Mine}, instigator});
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

    for (auto const mine : contacts_) {
        trigger_mine(mine, {});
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
        auto const amount{blast.event.kind == BlastKind::Mine ? settings_.mine_damage
                                                              : settings_.bomb_damage};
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
