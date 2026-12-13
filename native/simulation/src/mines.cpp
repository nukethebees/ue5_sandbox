#include <ioj/sim/mines.h>

#include <ioj/sim/batch_operations.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/explosions.h>

#include <span>

namespace ioj::sim {
void Mines::initialise(std::span<Vector3f const> positions,
                       EntityLedger& ledger,
                       EntityTables& tables) {

    auto const count{static_cast<std::uint32_t>(positions.size())};
    entities_.set_num(count);
    auto const rows{entities_.view()};
    auto const locations{rows.view_locations().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        locations.set(i, positions[i]);
    }
    auto const ids{rows.entity_ids()};
    ledger.record_spawns(EntityType::Mine, ids);
    tables.shared.insert(ids);
    auto const shared_locations{tables.shared.stationary.values.view().view_locations().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        shared_locations.set(tables.shared.mine_lookup.rows[ids[i].index()].stationary,
                             positions[i]);
    }
    publish(tables);
}

void Mines::publish(EntityTables& tables) const {
    tables.lookups.for_type(EntityType::Mine).publish_rows(entities_.const_view().entity_ids(), {});
}

void Mines::resolve(EntityTables& tables,
                    DamageQueue const& damage,
                    ExplosionSystem& blasts,
                    EntityDeathInfo& deaths,
                    std::pmr::vector<MineIndex>& removals) {
    auto const events{damage.events_for(EntityType::Mine)};

    auto const triggered{entities_.view().triggered()};
    auto const handles{tables.lookups.for_type(EntityType::Mine).entries()};
    auto const locations{entities_.const_view().view_locations().resolve()};
    for (auto const id : events.damaged_entities()) {
        auto const row{handles[id.index()].index()};
        if (triggered[row]) {
            continue;
        }
        triggered[row] = 1;
        auto const location{locations[row]};
        removals.push_back(row);
        deaths.add(DeathReason::Unknown, id, EntityId{}, location);
        blasts.enqueue({location, BlastKind::Mine});
    }
    sort_removal_indices(removals);
}

void Mines::commit_removals(EntityTables& tables, std::span<MineIndex const> removals) {
    if (removals.empty()) {
        return;
    }
    auto const ids{entities_.const_view().entity_ids()};
    tables.shared.retire(ids, removals);
    tables.lookups.for_type(EntityType::Mine)
        .retire_rows(entities_.const_view().entity_ids(), removals);
    entities_.remove_at_swap(removals);
    publish(tables);
}
}
