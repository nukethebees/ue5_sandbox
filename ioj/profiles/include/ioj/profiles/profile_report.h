#pragma once

#include <ioj/kill_count.h>
#include <ioj/profiles/level_outcome_summary.h>
#include <ioj/profiles/profile_metadata.h>
#include <ioj/profiles/timestamp.h>

#include <vector>

namespace ioj::profiles {
struct ProfileReport {
    ProfileMetadata metadata;
    Timestamp last_played_at{};
    double total_simulation_duration_seconds{};
    KillCount total_kills{};
    std::vector<LevelOutcomeSummary> outcomes{};
};
}
