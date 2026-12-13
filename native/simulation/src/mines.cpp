#include <ioj/sim/mines.h>

#include <ioj/sim/batch_operations.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/explosions.h>
#include <ioj/sim/levels/blast_kind.h>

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
    tables.add_defaulted(EntityRuns{ids});
    auto const shared_locations{tables.locations(EntityType::Mine)};
    for (std::uint32_t i{}; i < count; ++i) {
        shared_locations.set(i, positions[i]);
    }
}

void Mines::resolve(EntityTables& tables,
                    DamageQueue const& damage,
                    ExplosionSystem& blasts,
                    EntityDeathInfo& deaths,
                    std::pmr::vector<EntityId>& removals) {
    auto const events{damage.events_for(EntityType::Mine)};

    auto const triggered_for{tables.bind_mine_triggers(entities_.view().triggered())};
    for (auto const id : events.damaged_entities()) {
        auto& triggered{triggered_for(id)};
        if (triggered) {
            continue;
        }
        triggered = 1;
        auto const location{tables.location(id)};
        removals.push_back(id);
        deaths.add(DeathReason::Unknown, id, EntityId{}, location);
        blasts.enqueue({location, BlastKind::Mine});
    }
}

void Mines::commit_removals(EntityTables& tables,
                            std::span<EntityId const> removals,
                            std::pmr::memory_resource& scratch) {
    if (removals.empty()) {
        return;
    }
    tables.remove_mines(entities_, removals, scratch);
}
}
