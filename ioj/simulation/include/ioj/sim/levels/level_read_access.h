#pragma once
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/levels/simulation_frame_events.h>
#include <ioj/sim/missiles/missile_entities.h>

#include <span>

namespace ioj::sim {
class EntityLedger;
struct EntityTables;
struct PlayerSpatialData;
struct LevelSim;
struct SimClock;

namespace capital_ships {
struct Sim;
}
namespace fighters {
struct Sim;
}
namespace lasers {
struct Sim;
}
namespace player {
struct Sim;
}
namespace turrets {
struct Sim;
}

// Borrow read-only simulations on demand. The level must outlive this facade.
// Storage views obtained from those simulations expire on advance or state mutation.
class LevelReadAccess {
  public:
    explicit LevelReadAccess(LevelSim const& level)
        : level_{level} {}

    auto capitals() const -> capital_ships::Sim const&;
    auto fighters() const -> fighters::Sim const&;
    auto turrets() const -> turrets::Sim const&;
    auto lasers() const -> lasers::Sim const&;
    auto missiles() const -> MissileEntities::CompactConstView;
    auto mine_ids() const -> std::span<EntityId const>;
    auto player() const -> player::Sim const*;
    auto frame_events() const -> SimulationFrameEvents const&;
    auto clock() const -> SimClock const&;
    auto entity_ledger() const -> EntityLedger const&;
    auto player_spatial_data() const -> PlayerSpatialData;
    auto entity_tables() const -> EntityTables const&;
    auto interpolation_alpha() const -> double;
  private:
    LevelSim const& level_;
};
} // namespace ioj::sim
