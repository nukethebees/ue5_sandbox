#pragma once
#include <ioj/kill_count.h>
#include <ioj/levels/level_outcome.h>
#include <ioj/profiles/timestamp.h>

#include <string>

namespace ioj::profiles {
struct LevelOutcomeSummary {
    std::string outcome_id{};
    std::string display_name{};
    Timestamp completed_at{};
    float simulation_duration_seconds{};
    KillCount kills{};
    LevelOutcome outcome{LevelOutcome::Defeat};
};
}
