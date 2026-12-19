#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/constrained_strings.h"
#include "ioj/kill_count.h"
#include "ioj/levels/level_outcome.h"
#include "ioj/levels/team.h"
#include "ioj/profiles/timestamp.h"
#include "ioj/s7/record_schema.h"
#include "ioj/sim/levels/run_end_reason.h"

#include <array>
#include <string_view>
namespace ioj::profiles {
struct ScoreRecord {
    bool operator==(ScoreRecord const&) const = default;
    Timestamp date{};
    NonEmptyString level_name;
    Team team{ioj::Team::White};
    LevelOutcome outcome{ioj::LevelOutcome::Defeat};
    sim::RunEndReason end_reason{ioj::sim::RunEndReason::LevelCompleted};
    KillCount kills{};
    ioj::NonNegativeFinite<float> time_seconds{};
};
} // namespace ioj::profiles
namespace ioj::s7 {
template <>
struct RecordSchema<profiles::ScoreRecord> {
    static constexpr std::string_view tag{"score"};
    static constexpr std::array<std::string_view, 7> field_names{
        "date", "level-name", "team", "outcome", "end-reason", "kills", "time-seconds"};
};
} // namespace ioj::s7
