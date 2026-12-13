#include <ioj/profiles/progression.h>

#include <algorithm>

namespace ioj::profiles {
namespace {
void accumulate_progress(LevelProgressSummary& summary, ScoreRecord const& record) {
    ++summary.attempt_count;
    summary.best_kills = std::max(summary.best_kills, record.kills);
    if (record.outcome != LevelOutcome::Victory) {
        return;
    }
    ++summary.completion_count;
    if (summary.best_completion_time_seconds < 0.f ||
        record.time_seconds < summary.best_completion_time_seconds) {
        summary.best_completion_time_seconds = record.time_seconds;
    }
}
}

auto summarize_all_level_progress(std::span<ScoreRecord const> records) -> LevelProgressByName {
    LevelProgressByName progress;
    for (auto const& record : records) {
        accumulate_progress(progress[record.level_name.ref()], record);
    }
    return progress;
}

auto level_completion_indicator_state(LevelProgressSummary const& progress,
                                      std::optional<float> const par_time_seconds)
    -> CompletionIndicatorState {
    if (progress.state() != LevelProgressState::Completed) {
        return CompletionIndicatorState::Incomplete;
    }
    if (par_time_seconds && progress.best_completion_time_seconds >= 0.f &&
        progress.best_completion_time_seconds <= *par_time_seconds) {
        return CompletionIndicatorState::ParAchieved;
    }
    return CompletionIndicatorState::Completed;
}
auto summarize_level_progress(levels::LevelId const& level_id, std::span<ScoreRecord const> records)
    -> LevelProgressSummary {
    LevelProgressSummary summary;
    for (auto const& record : records) {
        if (record.level_name.ref() != level_id.value) {
            continue;
        }
        accumulate_progress(summary, record);
    }
    return summary;
}
auto evaluate_unlock(std::span<levels::LevelId const> const prerequisites,
                     LevelProgressByName const& progress) -> UnlockStatus {
    UnlockStatus status;
    for (auto const& id : prerequisites) {
        auto const found{progress.find(id.value)};
        auto const satisfied{found != progress.end() && found->second.completion_count > 0};
        status.criteria.push_back({id, satisfied});
    }
    return status;
}
}
