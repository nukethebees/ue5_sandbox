#pragma once
#include <ioj/kill_count.h>
#include <ioj/profiles/timestamp.h>
#include <ioj/sim/levels/run_end_reason.h>

#include <string>

namespace ioj::profiles {
struct LevelOutcomeSummary {
    std::string outcome_id{};
    std::string display_name{};
    Timestamp completed_at{};
    float simulation_duration_seconds{};
    KillCount kills{};
    std::string result{};
    sim::RunEndReason end_reason{};
};
}
