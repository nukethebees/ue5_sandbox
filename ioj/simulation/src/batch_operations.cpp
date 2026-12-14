#include "ioj/sim/batch_operations.h"

#include <ioj/column_math.h>
#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/profiling.h>

#include <cassert>
#include <vector>

namespace ioj::sim {
namespace {
void gather_run(EntityTables const& tables,
                EntityTypeRun const& run,
                vectors3f::View output,
                vectors3f::View speeds,
                std::span<std::uint8_t> found) {
    auto const positions{tables.locations(run.type)};
    auto const velocities{is_moving(run.type) && !speeds.is_empty()
                              ? tables.motion(run.type).view_velocities().resolve()
                              : vectors3f::ConstView{}};
    auto const rows{tables.rows(run.type)};
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const index{run.ids[i].index()};
        auto const dest{run.caller_index(i)};
        auto const source{index < rows.size() ? rows[index] : EntityTables::missing_row};
        auto const present{source != EntityTables::missing_row};
        output.set(dest, present ? positions[source] : Vector3f{});
        if (!speeds.is_empty()) {
            speeds.set(dest, present && !velocities.is_empty() ? velocities[source] : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = present;
        }
    }
}
}

void gather_motion(EntityTables const& tables,
                   PlayerSpatialData const& player,
                   EntityRuns const& batch,
                   vectors3f::View positions,
                   vectors3f::View velocities,
                   std::span<std::uint8_t> found) {
    auto const count{positions.num()};
    assert(count == batch.ids.size() && (velocities.is_empty() || velocities.num() == count));
    assert(found.empty() || found.size() == count);
    auto const write_player{[&](std::uint32_t dest, bool live) {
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
        auto const end{static_cast<std::uint32_t>(run.ids.size())};
        if (run.type == EntityType::PlayerShip) {
            for (std::uint32_t i{}; i < end; ++i) {
                write_player(run.caller_index(i), run.ids[i] == player.id);
            }
        } else {
            gather_run(tables, run, positions, velocities, found);
        }
        processed += end;
    }
    for (auto i{processed}; i < count; ++i) {
        write_player(batch.output_row(i), false);
    }
}

void resolve_damage_events(DamageBatch damage,
                           EntityTables& tables,
                           std::pmr::vector<EntityId>& removals,
                           EntityDeathInfo& deaths) {
    SANDBOX_PROFILE_SCOPE("resolve_damage_events");
    if (damage.recipients.empty()) {
        return;
    }

    auto const events{damage.events.resolve()};
    auto const ids{events.damaged_entities()};
    auto const amounts{events.damage_amounts()};
    auto const instigators{events.instigators()};
    auto const type{ids.front().entity_type()};
    auto const healths{tables.healths()};
    auto const locations{tables.locations(type)};
    auto const rows{tables.rows(type)};
    for (auto const range : damage.recipients) {
        auto const id{ids[range.offset]};
        auto lethal{range.offset};
        if (is_team_agent(type)) {
            lethal = apply_damage(healths[team_agent_index(id)], amounts, range);
            if (lethal == range.end()) {
                continue;
            }
        }

        auto const killer{type == EntityType::Mine ? EntityId{} : instigators[lethal]};
        auto const reason{killer.is_valid() ? DeathReason::Combat : DeathReason::Unknown};
        deaths.add(reason, id, killer, locations[rows[id.index()]]);
        removals.push_back(id);
    }
}
}
