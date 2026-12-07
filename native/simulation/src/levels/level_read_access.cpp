#include <ioj/sim/levels/level_read_access.h>

#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/sim_clock.h>

namespace ioj::sim {
auto LevelReadAccess::capitals() const -> capital_ships::Sim const& {
    return level_.capital_ships();
}
auto LevelReadAccess::fighters() const -> fighters::Sim const& {
    return level_.fighters();
}
auto LevelReadAccess::repair_craft() const -> repair_craft::Sim const& {
    return level_.repair_craft();
}
auto LevelReadAccess::turrets() const -> turrets::Sim const& {
    return level_.turrets();
}
auto LevelReadAccess::spinners() const -> spinners::Sim const& {
    return level_.spinners();
}
auto LevelReadAccess::lasers() const -> lasers::Sim const& {
    return level_.lasers();
}
auto LevelReadAccess::energy_beams() const -> beams::EnergyBeams const& {
    return level_.beams_.energy();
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
auto LevelReadAccess::infrastructure() const -> InfrastructureEntities const& {
    return level_.infrastructure_;
}
auto LevelReadAccess::economy() const -> Economy const& {
    return level_.economy_;
}
auto LevelReadAccess::ordnance() const -> ordnance::Sim const& {
    return level_.ordnance_;
}
auto LevelReadAccess::relationships() const -> TeamRelationships const& {
    return level_.relationships_;
}

auto LevelReadAccess::interpolation_alpha() const -> double {
    return clock().interpolation_alpha();
}
} // namespace ioj::sim
