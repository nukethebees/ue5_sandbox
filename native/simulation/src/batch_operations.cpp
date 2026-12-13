#include "ioj/sim/batch_operations.h"

#include <ioj/column_math.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>

#include <cassert>

namespace ioj::sim {
void EntityTables::gather_motion(EntityRuns const& batch,
                                 EntityTypeRun run,
                                 vectors3f::View output,
                                 vectors3f::View speeds,
                                 std::span<std::uint8_t> found) const {
    auto const positions{locations(run.type)};
    auto const velocities{is_moving(run.type) && !speeds.is_empty()
                              ? motion(run.type).view_velocities().resolve()
                              : vectors3f::ConstView{}};
    order(run.type).gather(batch, run, positions, velocities, output, speeds, found);
}
void DenseOrder::gather(EntityRuns const& batch,
                        EntityTypeRun run,
                        vectors3f::ConstView positions,
                        vectors3f::ConstView velocities,
                        vectors3f::View output,
                        vectors3f::View speeds,
                        std::span<std::uint8_t> found) const {
    auto const end{run.rows.end()};
    for (auto i{run.rows.offset}; i < end; ++i) {
        auto const id{batch.ids[i]};
        auto const dest{batch.output_row(i)};
        auto const present{contains(id)};
        auto const source{present ? position(id) : 0u};
        output.set(dest, present ? positions[source] : Vector3f{});
        if (!speeds.is_empty()) {
            speeds.set(dest, present && !velocities.is_empty() ? velocities[source] : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = present;
        }
    }
}

void EntityTables::scatter_motion(std::span<EntityId const> ids,
                                  vectors3f::ConstView positions,
                                  vectors3f::ConstView velocities) {
    auto const count{positions.num()};
    assert(count == ids.size() && count == velocities.num());
    for (std::uint32_t first{}; first < count;) {
        auto const type{ids[first].entity_type()};
        auto end{first + 1};
        while (end < count && ids[end].entity_type() == type) {
            ++end;
        }
        auto const n{end - first};
        auto& block{storage_.motion.block(type)};
        block.order.scatter(ids, {first, n}, positions, velocities, block.view());
        first = end;
    }
}
void DenseOrder::scatter(std::span<EntityId const> ids,
                         IndexSpan range,
                         vectors3f::ConstView positions,
                         vectors3f::ConstView velocities,
                         motion::CompactView destination) const {
    auto const output{destination.view_locations().resolve()};
    auto const speeds{destination.view_velocities().resolve()};
    auto const end{range.end()};
    for (auto i{range.offset}; i < end; ++i) {
        auto const target{position(ids[i])};
        output.set(target, positions[i]);
        speeds.set(target, velocities[i]);
    }
}

void EntityAccess::gather_motion(EntityRuns const& batch,
                                 vectors3f::View positions,
                                 vectors3f::View velocities,
                                 std::span<std::uint8_t> found) const {
    auto const count{positions.num()};
    assert(count == batch.ids.size() && (velocities.is_empty() || velocities.num() == count));
    assert(found.empty() || found.size() == count);
    auto const write_player{[&](std::uint32_t i, bool live) {
        auto const dest{batch.output_row(i)};
        positions.set(dest, live ? player.location : Vector3f{});
        if (!velocities.is_empty()) {
            velocities.set(dest, live ? player.velocity : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = live;
        }
    }};
    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        auto const end{run.rows.end()};
        if (run.type == EntityType::PlayerShip) {
            for (auto i{run.rows.offset}; i < end; ++i) {
                write_player(i, batch.ids[i] == player.id);
            }
        } else {
            tables.gather_motion(batch, run, positions, velocities, found);
        }
        processed = end;
    }
    for (auto i{processed}; i < count; ++i) {
        write_player(i, false);
    }
}

void resolve_damage_events(DirectDamageEvents::CompactConstView damage_events,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& entity_death_info) {
    SANDBOX_PROFILE_SCOPE("resolve_damage_events");

    auto const n_direct_events{damage_events.num()};
    auto const removal_count{removals.size()};
    auto const death_count{entity_death_info.num()};
    removals.resize(removal_count + static_cast<std::size_t>(n_direct_events));
    entity_death_info.add_uninitialised(n_direct_events);

    auto current_removal_count{static_cast<std::uint32_t>(removal_count)};
    auto current_death_count{death_count};
    auto const damaged_entities{damage_events.damaged_entities()};
    auto const damage_amounts{damage_events.damage_amounts()};
    auto const instigators{damage_events.instigators()};
    auto const deaths{entity_death_info.view()};
    auto const death_reasons{deaths.reasons()};
    auto const victims{deaths.victims()};
    auto const killers{deaths.killers()};
    auto const death_locations{deaths.locations()};
    if (!n_direct_events) {
        return;
    }
    for (std::uint32_t event_index{}; event_index < n_direct_events; ++event_index) {
        auto const element{static_cast<std::size_t>(event_index)};
        auto const id{damaged_entities[element]};
        auto& health{tables.health(id)};
        if (is_dead(health)) {
            continue;
        }
        auto const requested_damage{damage_amounts[element]};
        if (requested_damage == 0) {
            continue;
        }
        health.set_value(health.value() - requested_damage);
        if (is_alive(health)) {
            continue;
        }

        removals[static_cast<std::size_t>(current_removal_count++)] = id;
        auto const instigator{instigators[element]};
        auto const reason{instigator.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
        death_reasons[current_death_count] = reason;
        victims[current_death_count] = id;
        killers[current_death_count] = instigator;
        death_locations[current_death_count] = tables.location(id);
        ++current_death_count;
    }
    removals.resize(static_cast<std::size_t>(current_removal_count));
    entity_death_info.set_num(current_death_count);
}

}
