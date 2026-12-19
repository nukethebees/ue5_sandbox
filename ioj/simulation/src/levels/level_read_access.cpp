#include <ioj/sim/levels/level_read_access.h>

#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/time/sim_clock.h>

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
auto LevelReadAccess::mine_ids() const -> std::span<EntityId const> {
    return level_.mine_ids();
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
auto LevelReadAccess::entity_tables() const -> EntityTables const& {
    return level_.entity_tables();
}

auto LevelReadAccess::interpolation_alpha() const -> double {
    return clock().interpolation_alpha();
}
} // namespace ioj::sim
