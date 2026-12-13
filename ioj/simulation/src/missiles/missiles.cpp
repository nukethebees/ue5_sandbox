#include <ioj/sim/missiles/missiles.h>

#include <ioj/duration.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/collision/entity_overlaps.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/time/sim_clock.h>

#include <algorithm>

namespace ioj::sim {
Missiles::Missiles(std::pmr::memory_resource& memory,
                   settings::Missiles config,
                   SimClock const& clock)
    : speed_{config.projectile_speed}
    , lifetime_{clock.duration_to_tick_period(Duration::make(config.lifetime.get())).get()}
    , entities_{memory}
    , launches_{memory} {}

void Missiles::commit_launches(EntityLedger& ledger, EntityTables& tables) {
    auto const count{
        std::min(launches_.num(), tables.available(EntityType::Missile, ledger.issued_counts()))};
    if (!count) {
        launches_.reset();
        return;
    }
    auto const first{entities_.num()};
    entities_.add_defaulted(count);
    auto const rows{entities_.view(first, count)};
    auto const ids{rows.entity_ids()};
    ledger.record_spawns(EntityType::Missile, ids);
    tables.append(EntityType::Missile, ids);
    auto const requests{launches_.const_view()};
    auto const origins{requests.view_origins().resolve()};
    auto const headings{requests.view_directions().resolve()};
    auto const sources{requests.instigator_ids()};
    auto const orientations{tables.orientations(EntityType::Missile).slice(first, count)};
    auto const instigators{rows.instigator_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const motion_rows{tables.motion(EntityType::Missile).right(count)};
    auto const locations{motion_rows.view_locations().resolve()};
    auto const speeds{motion_rows.view_velocities().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const velocity{headings[i] * speed_.get()};
        locations.set(i, origins[i]);
        speeds.set(i, velocity);
        orientations.set(i, quaternion_from_forward(headings[i]));
        instigators[i] = sources[i];
        ticks[i] = lifetime_;
    }
    launches_.reset();
}

void Missiles::filter_launch_contacts(EntityTables const& tables,
                                      collision::EntityEntityOverlaps& pairs) {
    if (entities_.is_empty()) {
        return;
    }
    auto const rows{entities_.view()};
    auto const separated{rows.separated()};
    auto const sources{rows.instigator_ids()};
    auto const indices{tables.rows(EntityType::Missile)};
    auto const contacts{pairs.view()};
    auto const first{contacts.first_entities()};
    auto const second{contacts.second_entities()};
    auto const count{pairs.num()};
    std::uint32_t output{};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const missile{first[i].entity_type() == EntityType::Missile ? first[i] : second[i]};
        if (missile.entity_type() == EntityType::Missile) {
            auto const row{indices[missile.index()]};
            auto& state{separated[row]};
            auto const other{first[i] == missile ? second[i] : first[i]};
            if (!state && sources[row] == other) {
                state = 2;
                continue;
            }
        }
        first[output] = first[i];
        second[output++] = second[i];
    }
    pairs.set_num(output);
    for (auto& state : separated) {
        state = state == 2 ? 0 : 1;
    }
}

void Missiles::expire(DamageQueue& damage) {
    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const count{rows.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (--ticks[i] == TickCount{}) {
            damage.add(ids[i], 1, {});
        }
    }
}

void Missiles::resolve(EntityTables& tables,
                       DamageQueue const& damage,
                       ExplosionSystem& blasts,
                       EntityDeathInfo& deaths,
                       std::pmr::vector<EntityId>& removals) {
    auto const first{removals.size()};
    resolve_damage_events(damage.events_for(EntityType::Missile), tables, removals, deaths);

    auto const sources{entities_.const_view().instigator_ids()};
    auto const rows{tables.rows(EntityType::Missile)};
    auto const locations{tables.locations(EntityType::Missile)};
    for (auto const id : std::span{removals}.subspan(first)) {
        auto const row{rows[id.index()]};
        blasts.enqueue({locations[row], BlastKind::Missile, sources[row]});
    }
}

void Missiles::commit_removals(EntityTables& tables,
                               std::span<EntityId const> removals,
                               std::pmr::memory_resource& scratch) {
    if (removals.empty()) {
        return;
    }
    tables.remove_missiles(entities_, removals, scratch);
}
}
