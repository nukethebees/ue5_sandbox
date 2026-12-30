#pragma once
#include <ioj/constrained_numbers.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/fighters/fighter_spawn_queue.h>
#include <ioj/sim/fighters/phase_inputs.h>
#include <ioj/sim/levels/event_handle.h>
#include <ioj/sim/levels/fighter_launch_column.h>
#include <ioj/sim/levels/level_entity_ref.h>
#include <ioj/sim/levels/level_spawn_tables.h>
#include <ioj/team_array.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <limits>
#include <span>

namespace ioj::sim::capital_ships {
struct Sim;
}

namespace ioj::sim::turrets {
struct Sim;
}

namespace ioj::sim::fighters {
struct Sim;
}

namespace ioj::sim {
class LevelEventManager;
struct EntityTables;
struct SpawnContext;

struct EntityFrameChanges;
struct LevelSpawnContext {
    EntityFrameChanges& capital_changes;
    EntityFrameChanges& turret_changes;
    capital_ships::Sim& capitals;
    turrets::Sim& turrets;
    fighters::Sim& fighters;
    fighters::PreparationInputs fighter_inputs;
};

// Spawn authored entities. Schedule carrier fighter waves.
class LevelSpawnManager {
    using SpawnRequestCount = std::uint16_t;

    struct CarrierLaunch {
        Team team;
        FighterLaunchFrame frame;
    };

    struct FighterSpawnSource {
        EntityId capital_id{};
        float remaining_delay{};
        float cooldown{};
    };

  public:
    LevelSpawnManager(std::span<settings::FighterLaunchPoint const> launch_points,
                      std::uint16_t column_launch_count,
                      EntityCount max_live_carrier_fighters,
                      TeamCount team_count,
                      float clearance_buffer);
    LevelSpawnManager(LevelSpawnManager const&) = delete;
    LevelSpawnManager(LevelSpawnManager&&) = delete;
    auto operator=(LevelSpawnManager const&) -> LevelSpawnManager& = delete;
    auto operator=(LevelSpawnManager&&) -> LevelSpawnManager& = delete;

    void initialise(std::uint32_t entity_count) noexcept;
    void set_entity_id(LevelEntityRef entity_index, EntityId id) noexcept;
    void process_event(EventHandle event,
                       LevelEventManager const& events,
                       LevelSpawnContext const& level);
    void queue_fighter_spawns(float dt, EntityTables const& tables, EntityAABBs const& bounds);
    void commit_carrier_launches(LevelSpawnContext const& level);
    auto entity_ids() const noexcept -> std::span<EntityId const> { return entity_ids_; }

  private:
    void spawn_fighters(FighterSpawnQueue const& placements,
                        std::uint32_t first,
                        std::uint32_t count,
                        LevelSpawnContext const& level);
    void spawn_carrier_fighters(CarrierLaunch const& launch,
                                SpawnRequestCount count,
                                LevelSpawnContext const& level);
    void spawn_capitals(LevelCapitalSpawnEvents const& events,
                        std::uint32_t first,
                        std::uint32_t count,
                        capital_ships::Sim& capital_ships,
                        SpawnContext context,
                        EntityFrameChanges& changes);
    void spawn_turrets(LevelTurretSpawnEvents const& events,
                       std::uint32_t first,
                       std::uint32_t count,
                       turrets::Sim& turrets,
                       SpawnContext context,
                       EntityFrameChanges& changes);

    VirtualArray<EntityId> entity_ids_{
        Positive<std::uint32_t>::make(std::numeric_limits<std::uint32_t>::max())};
    VirtualArray<settings::FighterLaunchPoint> launch_points_;
    SpawnRequestCount fighters_per_carrier_launch_;
    EntityCount max_live_carrier_fighters_per_team_;
    VirtualArray<CarrierLaunch> carrier_launches_;
    FighterSpawnQueue launch_placements_;
    float clearance_buffer_;
    VirtualArray<FighterSpawnSource> fighter_spawn_sources_;
};
}
