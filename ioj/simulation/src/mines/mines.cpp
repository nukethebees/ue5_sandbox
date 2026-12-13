#include <ioj/sim/mines/mines.h>

#include <ioj/sim/batch_operations.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/explosions/explosions.h>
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
    auto const first{removals.size()};
    resolve_damage_events(damage.events_for(EntityType::Mine), tables, removals, deaths);

    for (auto const id : std::span{removals}.subspan(first)) {
        blasts.enqueue({tables.location(id), BlastKind::Mine});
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
