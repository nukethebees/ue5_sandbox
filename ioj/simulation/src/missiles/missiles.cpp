#include <ioj/sim/missiles/missiles.h>

#include <ioj/duration.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/health_manager.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_operations.h>

#include <algorithm>
#include <cstdint>
#include <span>

namespace ioj::sim {
Missiles::Missiles(std::pmr::memory_resource& memory,
                   settings::Missiles config,
                   SimClock const& clock)
    : speed_{config.projectile_speed}
    , lifetime_{clock.duration_to_tick_period(Duration::make(config.lifetime.get())).get()}
    , local_rows_{memory} {}

void Missiles::commit_launches(EntityLedger& ledger, EntityTables& tables) {
    auto const count{std::min(launches_.size(), tables.available(EntityType::Missile, ledger))};
    if (!count) {
        launches_.reset();
        return;
    }

    entities_.reserve(entities_.size() + count);
    auto const first{entities_.unchecked_add_uninitialised(count)};
    auto const ids{std::span{entities_.entity_ids(first), count}};
    ledger.record_spawns(EntityType::Missile, ids);
    tables.append(EntityType::Missile, ids.front().index(), count);
    local_rows_.append(ids, first);

    auto const& requests{launches_};
    std::copy_n(requests.instigator_ids(), count, entities_.instigator_ids(first));
    std::fill_n(entities_.remaining_ticks(first), count, lifetime_);

    auto& motion{tables.motion(EntityType::Missile)};
    copy_vectors(locations(motion).slice(first, count), origins(requests).slice(0, count));

    auto const headings{directions(requests).slice(0, count)};
    auto const orientations{tables.orientations(EntityType::Missile).slice(first, count)};
    auto const speeds{velocities(motion).slice(first, count)};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const heading{headings[i]};
        auto const rotation{quaternion_from_forward(heading)};
        speeds.set(i, heading * speed_.get());
        orientations.set(i, rotation);
    }

    launches_.reset();
}

void Missiles::expire(HealthManager& health_manager) {
    auto const count{entities_.size()};
    if (count == 0) {
        return;
    }

    auto const [changes, first] = health_manager.append_uninitialised(count);
    auto const recipients{changes.recipients(first)};
    auto const deltas{changes.deltas(first)};
    auto const instigators{changes.instigators(first)};
    auto const ids{entities_.entity_ids()};
    auto const ticks{entities_.remaining_ticks()};

    HealthChangeCount written{};
    for (std::uint32_t i{}; i < count; ++i) {
        if (--ticks[i] == TickCount{}) {
            recipients[written] = ids[i];
            deltas[written] = -1;
            instigators[written] = {};
            ++written;
        }
    }

    changes.unchecked_resize(first + written);
}

auto Missiles::launcher_id(EntityId const missile) const -> EntityId {
    return entities_.instigator_ids()[local_rows_[missile]];
}

void Missiles::commit_removals(EntityTables& tables, std::span<EntityId const> removals) {
    if (removals.empty()) {
        return;
    }
    tables.remove(removals);
    auto const local_ids{entities_.entity_ids()};
    for (auto const id : removals) {
        auto const row{local_rows_.remove(id, local_ids[entities_.size() - 1])};
        entities_.unchecked_remove_at_swap(row);
    }
}
}
