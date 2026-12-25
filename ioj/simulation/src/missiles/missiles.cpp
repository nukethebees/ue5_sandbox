#include <ioj/sim/missiles/missiles.h>

#include <ioj/duration.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/time/sim_clock.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ioj::sim {
Missiles::Missiles(std::pmr::memory_resource& memory,
                   settings::Missiles config,
                   SimClock const& clock)
    : speed_{config.projectile_speed}
    , lifetime_{clock.duration_to_tick_period(Duration::make(config.lifetime.get())).get()}
    , entities_{memory}
    , local_rows_{memory}
    , launches_{memory} {}

void Missiles::commit_launches(EntityLedger& ledger, EntityTables& tables) {
    auto const count{std::min(launches_.num(), tables.available(EntityType::Missile, ledger))};
    if (!count) {
        launches_.reset();
        return;
    }
    auto const first{entities_.num()};
    entities_.add_defaulted(count);
    auto const rows{entities_.view(first, count)};
    auto const ids{rows.entity_ids()};
    ledger.record_spawns(EntityType::Missile, ids);
    tables.append(EntityType::Missile, ids.front().index(), count);
    local_rows_.append(ids, first);
    auto const requests{launches_.const_view()};
    auto const origins{requests.origins().resolve()};
    auto const headings{requests.directions().resolve()};
    auto const sources{requests.instigator_ids()};
    auto const orientations{tables.orientations(EntityType::Missile).slice(first, count)};
    auto const instigators{rows.instigator_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const motion_rows{tables.motion(EntityType::Missile).right(count)};
    auto const locations{motion_rows.locations()};
    auto const speeds{motion_rows.velocities()};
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

void Missiles::expire(DamageQueue& damage) {
    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const ticks{rows.remaining_ticks()};
    auto const expiring{std::ranges::count(ticks, TickCount{1})};
    auto const batch{damage.append_uninitialised(static_cast<std::size_t>(expiring))};
    auto const recipients{batch.damaged_entities()};
    auto const amounts{batch.damage_amounts()};
    auto const instigators{batch.instigators()};

    std::uint32_t output{};
    auto const count{rows.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (--ticks[i] == TickCount{}) {
            recipients[output] = ids[i];
            amounts[output] = 1;
            instigators[output] = {};
            ++output;
        }
    }
}

auto Missiles::launcher_id(EntityId const missile) const -> EntityId {
    return entities_.const_view().instigator_ids()[local_rows_[missile]];
}

void Missiles::commit_removals(EntityTables& tables, std::span<EntityId const> removals) {
    if (removals.empty()) {
        return;
    }
    tables.remove(removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.num() - 1])};
        entities_.remove_at_swap(row, 1);
    }
}
}
