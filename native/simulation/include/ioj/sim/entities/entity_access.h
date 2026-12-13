#pragma once

#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/player/player_spatial_data.h>

#include <cassert>
#include <cstdint>
#include <span>

namespace ioj::sim {
struct EntityAccess {
    EntityTables const& tables;
    PlayerSpatialData player{};

    auto contains(EntityId id) const -> bool {
        return id.is_valid() &&
               (id.entity_type() == EntityType::PlayerShip ? id == player.id : tables.contains(id));
    }
    auto team(EntityId id) const -> Team {
        return id.entity_type() == EntityType::PlayerShip ? player.team : tables.team(id);
    }
    auto health(EntityId id) const -> Health {
        return id.entity_type() == EntityType::PlayerShip ? player.health : tables.health(id);
    }
    auto velocity(EntityId id) const -> Vector3f {
        return id.entity_type() == EntityType::PlayerShip ? player.velocity : tables.velocity(id);
    }
    auto orientation(EntityId id) const -> Quaternion4f {
        return id.entity_type() == EntityType::PlayerShip ? player.orientation
                                                          : tables.orientation(id);
    }
    auto location(EntityId id) const -> Vector3f {
        return id.entity_type() == EntityType::PlayerShip ? player.location : tables.location(id);
    }

    void gather_health(EntityRuns const& batch, std::span<Health> output) const {
        gather_hulls(batch, tables.healths(), player.health, output);
    }
    void gather_teams(EntityRuns const& batch, std::span<Team> output) const {
        gather_hulls(batch, tables.teams(), player.team, output);
    }
    void gather_orientations(EntityRuns const& batch, quaternion4fs::View output) const;
    void gather_motion(EntityRuns const& batch,
                       vectors3f::View locations,
                       vectors3f::View velocities = {},
                       std::span<std::uint8_t> found = {}) const;
  private:
    void gather_hulls(EntityRuns const& batch,
                      auto const& table,
                      auto player_value,
                      auto output) const {
        assert(output.size() == batch.ids.size());
        std::uint32_t processed{};
        for (auto const& run : batch.populated()) {
            auto const end{static_cast<std::uint32_t>(run.ids.size())};
            processed += end;
            if (run.type == EntityType::PlayerShip || !is_hull(run.type)) {
                for (std::uint32_t i{}; i < end; ++i) {
                    output[run.caller_index(i)] =
                        run.ids[i] == player.id ? player_value : decltype(player_value){};
                }
            } else {
                table.gather(run, output);
            }
        }
        auto const count{output.size()};
        for (auto i{processed}; i < count; ++i) {
            output[batch.output_row(i)] = {};
        }
    }
};
} // namespace ioj::sim
