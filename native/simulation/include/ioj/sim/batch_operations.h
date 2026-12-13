#pragma once
#include <ioj/sim/damage_batch.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/index_span.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct EntityDeathInfo;

// Return the first lethal hit's index, or the end of the range for a survivor.
inline auto apply_damage(Health& health, std::span<std::int32_t const> amounts, IndexSpan range)
    -> std::uint32_t {
    auto const end{range.end()};
    for (auto i{range.offset}; i < end; ++i) {
        health.set_value(health.value() - amounts[i]);
        if (is_dead(health)) {
            return i;
        }
    }
    return end;
}

// Recipients are validated by DamageQueue::prepare before resolution.
void resolve_damage_events(DamageBatch damage,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& entity_death_info);

}
