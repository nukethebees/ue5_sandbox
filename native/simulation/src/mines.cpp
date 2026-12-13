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
    auto const ids{rows.entity_ids()};
    ledger.record_spawns(EntityType::Mine, ids);
    auto const added{tables.shared.insert_mines(ids, entities_)};
    auto const shared_locations{added.stationary.view_locations().resolve()};
    for (std::uint32_t i{}; i < count; ++i) {
        shared_locations.set(i, positions[i]);
    }
}

void Mines::resolve(EntityTables& tables,
                    DamageQueue const& damage,
                    ExplosionSystem& blasts,
                    EntityDeathInfo& deaths,
                    std::pmr::vector<MineIndex>& removals) {
    auto const events{damage.events_for(EntityType::Mine)};

    auto const triggered{entities_.view().triggered()};
    auto const handles{tables.shared.mine_lookup.const_view().mines()};
    auto const locations{tables.shared.stationary.const_view().view_locations().resolve()};
    auto const stationary{tables.shared.mine_lookup.const_view().stationary()};
    for (auto const id : events.damaged_entities()) {
        auto const row{handles[id.index()].index()};
        if (triggered[row]) {
            continue;
        }
        triggered[row] = 1;
        auto const location{locations[stationary[id.index()].index()]};
        removals.push_back(row);
        deaths.add(DeathReason::Unknown, id, EntityId{}, location);
        blasts.enqueue({location, BlastKind::Mine});
    }
    sort_removal_indices(removals);
}

void Mines::commit_removals(EntityTables& tables,
                            std::span<MineIndex const> removals,
                            std::pmr::memory_resource& scratch) {
    if (removals.empty()) {
        return;
    }
    tables.shared.retire_mines(entities_, removals, scratch);
}
}
