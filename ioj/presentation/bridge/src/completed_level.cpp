#include <ioj/bridge/completed_level.h>

#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/level_sim.h>

namespace ioj::bridge {
auto completed_level(sim::LevelSim const& simulation, sim::LevelResult const& result)
    -> profiles::CompletedLevel {
    auto const* player{simulation.player_ship_simulation()};
    auto const team{
        player ? std::optional{simulation.entity_tables()
                                   .teams()[sim::team_agent_index(player->unique_entity_id)]}
               : std::nullopt};
    auto const outcome{!result.winner ? LevelOutcome::Stopped
                                      : (!team || *team == *result.winner ? LevelOutcome::Victory
                                                                          : LevelOutcome::Defeat)};
    return profiles::CompletedLevel{
        simulation.level_metadata(),
        result.reason,
        result.winner,
        team,
        outcome,
        Duration::make(sim::simulation_time(result.tick, simulation.clock().tick_period())),
        team ? simulation.entity_ledger().count_kills(*team) : 0};
}

}
