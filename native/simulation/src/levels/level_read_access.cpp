#include <ioj/sim/levels/level_read_access.h>

#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/sim_clock.h>

namespace ioj::sim {
auto LevelReadAccess::capitals() const -> capital_ships::Sim const& {
    return level_.capital_ships();
}
auto LevelReadAccess::fighters() const -> fighters::Sim const& {
    return level_.fighters();
}
auto LevelReadAccess::turrets() const -> turrets::Sim const& {
    return level_.turrets();
}
auto LevelReadAccess::missiles() const -> MissileEntities::CompactConstView {
    return level_.missiles();
}
auto LevelReadAccess::mines() const -> MineEntities::CompactConstView {
    return level_.mines();
}
auto LevelReadAccess::lasers() const -> lasers::Sim const& {
    return level_.lasers();
}
auto LevelReadAccess::player() const -> player::Sim const* {
    return level_.player_ship_simulation();
}
auto LevelReadAccess::frame_events() const -> SimulationFrameEvents const& {
    return level_.frame_events_;
}
auto LevelReadAccess::clock() const -> SimClock const& {
    return level_.clock();
}
auto LevelReadAccess::entity_ledger() const -> EntityLedger const& {
    return level_.entity_ledger();
}
auto LevelReadAccess::entities() const -> EntityAccess {
    auto const* ship{player()};
    if (!ship) {
        return {entity_tables()};
    }
    auto const& physical{ship->physical_state()};
    return {entity_tables(),
            {ship->is_alive() ? ship->unique_entity_id : EntityId{},
             physical.transform.location,
             physical.transform.rotation,
             physical.velocity,
             ship->team,
             ship->health().health}};
}
auto LevelReadAccess::entity_tables() const -> EntityTables const& {
    return level_.entity_tables();
}

auto LevelReadAccess::interpolation_alpha() const -> double {
    return clock().interpolation_alpha();
}
} // namespace ioj::sim
