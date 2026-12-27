#include <ioj/bridge/level_score.h>

#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/levels/level_outcome.h>
#include <ioj/profiles/timestamp.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/time/sim_time.h>

namespace ioj::bridge {
auto make_level_score(sim::LevelSim const& simulation, sim::LevelResult const& result)
    -> std::optional<profiles::ScoreRecord> {
    auto const kind{result.outcome.kind()};
    if (!sim::is_completed(kind)) {
        return std::nullopt;
    }

    auto const* player{simulation.player_ship_simulation()};
    if (!player) {
        return std::nullopt;
    }

    auto const team{simulation.entity_tables().teams()[player->entity_id()]};
    auto outcome{LevelOutcome::Stopped};
    if (kind == sim::RunOutcomeKind::Won) {
        outcome = result.outcome.won() == team ? LevelOutcome::Victory : LevelOutcome::Defeat;
    }

    auto const seconds{sim::simulation_time(result.tick, simulation.clock().tick_period())};
    return profiles::ScoreRecord{
        .date = profiles::current_timestamp(),
        .level_name = NonEmptyString::make(simulation.level_metadata().id.value),
        .team = team,
        .outcome = outcome,
        .kills = simulation.entity_ledger().count_kills(team),
        .time_seconds = NonNegativeFinite<float>::make(static_cast<float>(seconds)),
    };
}
}
