#pragma once
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type_run.h>
#include <ioj/sim/entities/health.h>

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct EntityDeathInfo;

// Events for the same recipient must see the health left by the preceding event.
inline void apply_hull_damage(auto& healths,
                              EntityTypeRun const& run,
                              std::span<std::int32_t const> amounts,
                              auto on_death) {
    auto const health_for{healths.bind(run.type)};
    auto const count{run.ids.size()};
    for (std::size_t i{}; i < count; ++i) {
        auto const id{run.ids[i]};
        auto& health{health_for(id)};
        if (is_dead(health) || amounts[i] == 0) {
            continue;
        }
        health.set_value(health.value() - amounts[i]);
        if (is_dead(health)) {
            on_death(i, id);
        }
    }
}

// Recipients are validated by DamageQueue::prepare before resolution.
void resolve_damage_events(DirectDamageEvents::CompactConstView damage_events,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& entity_death_info);

}
