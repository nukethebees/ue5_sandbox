#pragma once

#include <ioj/sim/beam_segment.h>
#include <ioj/sim/capital_ships/capital_entity_data.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/levels/level_spawn_tables.h>
#include <ioj/sim/repair_craft/repair_craft_entity_data.h>
#include <ioj/sim/repair_craft/repair_craft_sim_config.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class DamageQueue;
struct EntityDeathInfo;
struct EntityTables;
struct SpawnContext;
}

namespace ioj::sim::collision {
struct EntityAABBs;
}

namespace ioj::sim::tasks {
class TaskManager;
}

namespace ioj::sim::repair_craft {
struct Sim {
    Sim(RepairCraftSimConfig config, std::pmr::memory_resource& memory)
        : config_{config}
        , entities_{memory}
        , pulses_{&memory}
        , beam_segments_{&memory} {}

    [[nodiscard]] auto get_entities() const -> RepairCraftEntityData::CompactConstView {
        return entities_.const_view();
    }
    [[nodiscard]] auto beam_segments() const noexcept -> std::span<BeamSegment const> {
        return beam_segments_;
    }

    auto spawn(LevelRepairCraftSpawnEvents::CompactConstView spawns, SpawnContext context)
        -> std::span<EntityId const>;
    void publish(EntityTables& tables) const;
    void think(EntityTables& tables, tasks::TaskManager const& manager, Health ceiling);
    void apply_movement(float dt,
                        EntityTables& tables,
                        CapitalEntityData::CompactConstView capitals,
                        collision::EntityAABBs const& bounds,
                        std::pmr::vector<EntityId>& moved);
    void resolve(EntityTables& tables,
                 DamageQueue const& damage,
                 Health ceiling,
                 std::pmr::vector<std::uint32_t>& removals,
                 EntityDeathInfo& deaths);
    void remove_entities(EntityTables& tables, std::pmr::vector<std::uint32_t>& removals);

  private:
    struct RepairPulse {
        EntityId craft;
        EntityId capital;
        BeamSegment beam;
    };

    RepairCraftSimConfig config_;
    RepairCraftEntityData entities_;
    std::pmr::vector<RepairPulse> pulses_;
    std::pmr::vector<BeamSegment> beam_segments_;
};
}
