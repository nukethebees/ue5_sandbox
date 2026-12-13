#include <ioj/sim/missiles.h>

#include <ioj/sim/batch_operations.h>
#include <ioj/sim/collision/entity_overlaps.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/explosions.h>
#include <ioj/sim/sim_clock.h>

namespace ioj::sim {
void Missiles::initialise(settings::Missiles config, SimClock const& clock) {
    speed_ = config.projectile_speed;
    lifetime_ = clock.duration_to_tick_period(Duration::make(config.lifetime.get())).get();
}

void Missiles::commit_launches(EntityLedger& ledger, EntityTables& tables) {
    auto const count{launches_.num()};
    if (!count) {
        return;
    }
    auto const first{entities_.num()};
    entities_.add_defaulted(count);
    auto const rows{entities_.view(first, count)};
    auto const ids{rows.entity_ids()};
    ledger.record_spawns(EntityType::Missile, ids);
    auto& shared{tables.shared};
    auto const added{shared.insert_missiles(ids)};
    auto const requests{launches_.const_view()};
    auto const origins{requests.view_origins().resolve()};
    auto const headings{requests.view_directions().resolve()};
    auto const sources{requests.instigator_ids()};
    auto const directions{rows.view_directions().resolve()};
    auto const positions{rows.view_locations().resolve()};
    auto const velocities{rows.view_velocities().resolve()};
    auto const instigators{rows.instigator_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const motion_rows{added.motion};
    auto const locations{motion_rows.view_locations().resolve()};
    auto const speeds{motion_rows.view_velocities().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const velocity{headings[i] * speed_};
        locations.set(i, origins[i]);
        speeds.set(i, velocity);
        positions.set(i, origins[i]);
        velocities.set(i, velocity);
        directions.set(i, headings[i]);
        instigators[i] = sources[i];
        ticks[i] = lifetime_;
    }
    launches_.reset();
    tables.lookups.for_type(EntityType::Missile)
        .publish_rows(entities_.const_view().entity_ids(), {});
}

void Missiles::finish_motion(EntityTables const& tables) {
    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const locations{rows.view_locations().resolve()};
    auto const indices{tables.shared.missile_lookup.const_view().motion()};
    auto const positions{tables.shared.motion.const_view().view_locations().resolve()};
    auto const count{rows.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        locations.set(i, positions[indices[ids[i].index()].index()]);
    }
}

void Missiles::filter_launch_contacts(EntityTables const& tables,
                                      collision::EntityEntityOverlaps& pairs) {
    if (entities_.is_empty()) {
        return;
    }
    auto const handles{tables.lookups.for_type(EntityType::Missile).entries()};
    auto const rows{entities_.view()};
    auto const separated{rows.separated()};
    auto const sources{rows.instigator_ids()};
    auto const contacts{pairs.view()};
    auto const first{contacts.first_entities()};
    auto const second{contacts.second_entities()};
    auto const count{pairs.num()};
    std::uint32_t output{};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const missile{first[i].entity_type() == EntityType::Missile ? first[i] : second[i]};
        if (missile.entity_type() == EntityType::Missile) {
            auto const row{handles[missile.index()].index()};
            auto const other{first[i] == missile ? second[i] : first[i]};
            if (!separated[row] && sources[row] == other) {
                separated[row] = 2;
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
        if (--ticks[i] == 0) {
            damage.terminate(ids[i], DamageKind::Expiry);
        }
    }
}

void Missiles::resolve(EntityTables& tables,
                       DamageQueue const& damage,
                       ExplosionSystem& blasts,
                       EntityDeathInfo& deaths,
                       std::pmr::vector<ExplosionEvent>& effects,
                       std::pmr::vector<MissileIndex>& removals) {
    auto const events{damage.events_for(EntityType::Missile)};
    auto const rows{entities_.view()};
    auto const handles{tables.lookups.for_type(EntityType::Missile).entries()};
    auto const victims{events.damaged_entities()};
    auto const kinds{events.kinds()};
    auto const amounts{events.damage_amounts()};
    auto const killers{events.instigators()};
    auto const sources{rows.instigator_ids()};
    auto const positions{rows.view_locations().resolve()};
    auto const resolved{rows.resolved_deaths()};
    auto const count{events.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const id{victims[i]};
        auto const row{handles[id.index()].index()};
        if (resolved[row] || (kinds[i] == DamageKind::Damage && !amounts[i])) {
            continue;
        }
        resolved[row] = 1;
        removals.push_back(row);
        auto const position{positions[row]};
        deaths.add(killers[i].is_valid() ? DeathReason::Combat : DeathReason::Unknown,
                   id,
                   killers[i],
                   position);
        if (kinds[i] == DamageKind::Impact) {
            blasts.enqueue({position, BlastKind::Missile, sources[row]});
        } else {
            effects.push_back({position, BlastKind::Missile});
        }
    }
    sort_removal_indices(removals);
}

void Missiles::commit_removals(EntityTables& tables,
                               std::span<MissileIndex const> removals,
                               std::pmr::memory_resource& scratch) {
    if (removals.empty()) {
        return;
    }
    auto const ids{entities_.const_view().entity_ids()};
    tables.shared.retire_missiles(removals, scratch);
    auto& lookup{tables.lookups.for_type(EntityType::Missile)};
    lookup.retire_rows(ids, removals);
    entities_.remove_at_swap(removals);
    lookup.publish_rows(entities_.const_view().entity_ids(), {});
}
}
