#pragma once

#include <ioj/constrained_strings.h>
#include <ioj/kill_count.h>
#include <ioj/profiles/level_outcome_summary.h>
#include <ioj/profiles/timestamp.h>
#include <ioj/virtual_array.h>

namespace ioj {
struct ProfileReport {
    NonEmptyString profile_id;
    NonEmptyString display_name;
    Timestamp created_at{};
    Timestamp last_played_at{};
    double total_simulation_duration_seconds{};
    KillCount total_kills{};
    VirtualArray<LevelOutcomeSummary> outcomes{};
};
}
