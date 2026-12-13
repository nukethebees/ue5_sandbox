#include "ioj/sim/batch_operations.h"

#include <ioj/column_math.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>

#include <algorithm>
#include <functional>

namespace ioj::sim {
void EntityAccess::gather_motion(EntityRuns const& batch,
                                 vectors3f::View const output_locations,
                                 vectors3f::View const output_velocities,
                                 std::span<std::uint8_t> const found) const {
    auto const count{output_locations.num()};
    assert(batch.ids.size() == count &&
           (output_velocities.is_empty() || output_velocities.num() == count));
    assert(found.empty() || found.size() == count);
    auto const& shared{tables.shared};
    auto const motion{shared.motion.const_view()};
    auto const positions{motion.view_locations().resolve()};
    auto const velocities{motion.view_velocities().resolve()};
    auto const stationary{shared.stationary.const_view().view_locations().resolve()};

    auto const fighters{shared.fighter_lookup.const_view().fighters()};
    auto const fighter_locations{shared.fighter_lookup.const_view().motion()};
    auto const missiles{shared.missile_lookup.const_view().missiles()};
    auto const missile_locations{shared.missile_lookup.const_view().motion()};
    auto const mines{shared.mine_lookup.const_view().mines()};
    auto const mine_locations{shared.mine_lookup.const_view().stationary()};
    auto const capitals{shared.capital_ship_lookup.const_view().capitals()};
    auto const capital_ship_locations{shared.capital_ship_lookup.const_view().stationary()};
    auto const turrets{shared.turret_lookup.const_view().turrets()};
    auto const turret_locations{shared.turret_lookup.const_view().stationary()};

    auto const write{
        [&](std::uint32_t index, bool live, Vector3f location = {}, Vector3f velocity = {}) {
            auto const row{batch.output_row(index)};
            output_locations.set(row, location);
            if (!output_velocities.is_empty()) {
                output_velocities.set(row, velocity);
            }
            if (!found.empty()) {
                found[row] = live;
            }
        }};
    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        auto const end{run.rows.end()};
        auto const gather{
            [&](auto primary, auto rows, auto locations, vectors3f::ConstView speeds = {}) {
                for (auto i{run.rows.offset}; i < end; ++i) {
                    auto const slot{batch.ids[i].index()};
                    if (slot >= primary.size() || !primary[slot].is_valid()) {
                        write(i, false);
                        continue;
                    }
                    auto const source{rows[slot].index()};
                    write(i,
                          true,
                          locations[source],
                          speeds.is_empty() || output_velocities.is_empty() ? Vector3f{}
                                                                            : speeds[source]);
                }
            }};
        switch (run.type) {
            case EntityType::Fighter:
                gather(fighters, fighter_locations, positions, velocities);
                break;
            case EntityType::Missile:
                gather(missiles, missile_locations, positions, velocities);
                break;
            case EntityType::Mine:
                gather(mines, mine_locations, stationary);
                break;
            case EntityType::CapitalShip:
                gather(capitals, capital_ship_locations, stationary);
                break;
            case EntityType::Turret:
                gather(turrets, turret_locations, stationary);
                break;
            case EntityType::PlayerShip:
                for (auto i{run.rows.offset}; i < end; ++i) {
                    if (batch.ids[i] == player.id) {
                        write(i, true, player.location, player.velocity);
                    } else {
                        write(i, false);
                    }
                }
                break;
            default:
                std::unreachable();
        }
        processed = end;
    }
    for (auto i{processed}; i < count; ++i) {
        write(i, false);
    }
}

void sort_removal_indices(std::pmr::vector<std::uint32_t>& local_indices_to_remove) {
    std::ranges::sort(local_indices_to_remove, std::greater{});
}

void resolve_damage_events(DirectDamageEvents::CompactConstView damage_events,
                           EntityTables const& tables,
                           HealthView const healths,
                           std::pmr::vector<std::uint32_t>& local_indices_to_remove,
                           EntityDeathInfo& entity_death_info) {
    SANDBOX_PROFILE_SCOPE("resolve_damage_events");

    auto const n_direct_events{damage_events.num()};
    auto const removal_count{local_indices_to_remove.size()};
    auto const death_count{entity_death_info.num()};
    local_indices_to_remove.resize(removal_count + static_cast<std::size_t>(n_direct_events));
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
    tables.with_rows(damaged_entities.front().entity_type(), [&](auto handles) {
        for (std::uint32_t event_index{}; event_index < n_direct_events; ++event_index) {
            auto const element{static_cast<std::size_t>(event_index)};
            auto const id{damaged_entities[element]};
            auto const local_index{handles[id.index()].index()};
            auto& health{healths.health(id)};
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

            local_indices_to_remove[static_cast<std::size_t>(current_removal_count++)] =
                local_index;
            auto const instigator{instigators[element]};
            auto const reason{instigator.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
            death_reasons[current_death_count] = reason;
            victims[current_death_count] = id;
            killers[current_death_count] = instigator;
            death_locations[current_death_count] = tables.location(id);
            ++current_death_count;
        }
    });
    local_indices_to_remove.resize(static_cast<std::size_t>(current_removal_count));
    entity_death_info.set_num(current_death_count);
}

}
