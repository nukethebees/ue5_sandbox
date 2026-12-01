#pragma once
#include <ioj/duration.h>
#include <ioj/kill_count.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/profiles/score_record.h>
#include <ioj/sim/levels/run_end_reason.h>

#include <optional>
namespace ioj::profiles {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CompletedLevel {
    [[nodiscard]] auto score_eligible() const noexcept -> bool {
        return player_team.has_value() && reason != sim::RunEndReason::WorldEnd &&
               reason != sim::RunEndReason::OrchestratorReset;
    }

    levels::LevelMetadata metadata;
    sim::RunEndReason reason;
    std::optional<Team> winner;
    std::optional<Team> player_team;
    LevelOutcome outcome;
    Duration elapsed_time;
    KillCount player_team_kills;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CompletedLevelView {
    levels::LevelMetadataView metadata;
    sim::RunEndReason reason;
    std::optional<Team> winner;
    LevelOutcome outcome;
    Duration elapsed_time;
    KillCount player_team_kills;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto make_level_score(CompletedLevel const& level, Timestamp date) -> std::optional<ScoreRecord>;
}
