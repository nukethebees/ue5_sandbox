#include <ioj/sim/missiles/missiles.h>

#include <ioj/column_math.h>
#include <ioj/duration.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/time/sim_clock.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ioj::sim {
Missiles::Missiles(std::pmr::memory_resource& memory,
                   std::uint32_t const limit,
                   settings::Missiles config,
                   SimClock const& clock)
    : speed_{config.projectile_speed}
    , lifetime_{clock.duration_to_tick_period(Duration::make(config.lifetime.get())).get()}
    , entities_{limit, 0}
    , local_rows_{memory}
    , launches_{1, 0} {}

void Missiles::commit_launches(EntityLedger& ledger, EntityTables& tables) {
    auto const count{std::min(launches_.size(), tables.available(EntityType::Missile, ledger))};
    if (!count) {
        launches_.reset();
        return;
    }
    auto const first{entities_.size()};
    entities_.reserve(first + count);
    auto const rows{entities_.unchecked_add_defaulted(count)};
    auto const ids{rows.entity_ids()};
    ledger.record_spawns(EntityType::Missile, ids);
    tables.append(EntityType::Missile, ids.front().index(), count);
    local_rows_.append(ids, first);
    auto const requests{std::as_const(launches_).view()};
    auto const origins{requests.origins()};
    auto const headings{requests.directions()};
    auto const sources{requests.instigator_ids()};
    auto const orientations{tables.orientations(EntityType::Missile).slice(first, count)};
    auto const instigators{rows.instigator_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const motion_rows{tables.motion(EntityType::Missile).slice(first, count)};
    auto const locations{motion_rows.locations()};
    auto const speeds{motion_rows.velocities()};
    auto const orientations_xs{orientations.xs()};
    auto const orientations_ys{orientations.ys()};
    auto const orientations_zs{orientations.zs()};
    auto const orientations_ws{orientations.ws()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const heading{vector_at(headings, i)};
        auto const rotation{quaternion_from_forward(heading)};
        set_vector(locations, i, vector_at(origins, i));
        set_vector(speeds, i, heading * speed_.get());
        orientations_xs[i] = rotation.x();
        orientations_ys[i] = rotation.y();
        orientations_zs[i] = rotation.z();
        orientations_ws[i] = rotation.w();
        instigators[i] = sources[i];
        ticks[i] = lifetime_;
    }
    launches_.reset();
}

void Missiles::expire(DamageQueue& damage) {
    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const count{rows.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (--ticks[i] == TickCount{}) {
            damage.add(ids[i], 1, {});
        }
    }
}

auto Missiles::launcher_id(EntityId const missile) const -> EntityId {
    return entities_.view().instigator_ids()[local_rows_[missile]];
}

void Missiles::commit_removals(EntityTables& tables, std::span<EntityId const> removals) {
    if (removals.empty()) {
        return;
    }
    tables.remove(removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.size() - 1])};
        entities_.unchecked_remove_at_swap(row);
    }
}
}
