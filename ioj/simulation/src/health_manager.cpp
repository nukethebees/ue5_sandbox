#include <ioj/sim/health_manager.h>

#include <ioj/profiling/scope.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/missiles/missiles.h>

#include <cassert>
#include <cstdint>
#include <limits>
#include <utility>

namespace ioj::sim {
void HealthManager::add_change(EntityId const recipient,
                               Health::value_type const delta,
                               EntityId const instigator) noexcept {
    auto const first{changes_.size()};
    changes_.resize_uninitialised(first + 1);
    changes_.recipients()[first] = recipient;
    changes_.deltas()[first] = delta;
    changes_.instigators()[first] = instigator;
}

auto HealthManager::append_uninitialised(HealthChangeCount const count) noexcept
    -> HealthChangeBatch {
    auto const first{changes_.size()};
    assert(count <= std::numeric_limits<HealthChangeCount>::max() - first);
    changes_.resize_uninitialised(first + count);
    return {changes_, first};
}

void HealthManager::resolve_changes(EntityTables& tables,
                                    EntityLedger& ledger,
                                    Missiles const& missiles,
                                    ExplosionSystem& explosions,
                                    SimTick const tick,
                                    EntityDeathInfo& deaths,
                                    Removals& removals) {
    IOJ_PROFILE_SCOPE("HealthManager::resolve_changes");
    auto const recipients{changes_.recipients()};
    auto const deltas{changes_.deltas()};
    auto const instigators{changes_.instigators()};
    auto const rows{tables.rows()};
    auto& healths{tables.healths()};
    auto const& teams{tables.teams()};
    auto const count{changes_.size()};

    for (HealthChangeCount i{}; i < count; ++i) {
        auto const delta{deltas[i]};
        auto const id{recipients[i]};
        if (delta == 0 || !ledger.is_valid_unique_id(id)) {
            continue;
        }

        auto const type{id.entity_type()};
        auto const row{rows[entity_identity_offsets[type] + id.index()]};
        if (row == EntityTables::missing_row ||
            ledger.history(type).life_state()[id.index()] != LifeState::Alive) {
            continue;
        }

        if (is_health_bearing(type)) {
            auto& health{healths[id]};
            auto const current{health.value()};
            assert(std::in_range<Health::value_type>(std::int64_t{current} + delta));
            health.set_value(current + delta);
            if (health.is_alive()) {
                continue;
            }
        } else if (delta > 0) {
            continue;
        }

        auto const location{tables.locations(type)[row]};
        auto const killer{type == EntityType::Mine ? EntityId{} : instigators[i]};
        ledger.record_death(teams, id, killer, location, tick, deaths);
        removals[type].push_back(id);

        switch (type) {
            case EntityType::Mine:
                explosions.enqueue({location, BlastKind::Mine});
                break;
            case EntityType::Missile:
                explosions.enqueue({location, BlastKind::Missile, missiles.launcher_id(id)});
                break;
            default:
                break;
        }
    }

    changes_.reset();
}
} // namespace ioj::sim
