#pragma once

#include <ioj/levels/identifiers.h>
#include <ioj/profiles/completion_indicator_state.h>
#include <ioj/profiles/level_progress_summary.h>
#include <ioj/profiles/score_record.h>
#include <ioj/profiles/unlock_status.h>

#include <optional>
#include <span>
#include <string>
#include <unordered_map>

namespace ioj::profiles {

using LevelProgressByName = std::unordered_map<std::string, LevelProgressSummary>;

auto summarize_all_level_progress(std::span<ScoreRecord const> records) -> LevelProgressByName;
auto summarize_level_progress(levels::LevelId const& level_id, std::span<ScoreRecord const> records)
    -> LevelProgressSummary;
auto level_completion_indicator_state(LevelProgressSummary const& progress,
                                      std::optional<float> par_time_seconds)
    -> CompletionIndicatorState;
auto evaluate_unlock(std::span<levels::LevelId const> prerequisites,
                     LevelProgressByName const& progress) -> UnlockStatus;
}
