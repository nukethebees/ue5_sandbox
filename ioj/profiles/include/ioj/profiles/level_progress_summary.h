#pragma once
#include <ioj/kill_count.h>
#include <ioj/profiles/level_progress_state.h>

#include <cstdint>

namespace ioj::profiles {
struct LevelProgressSummary {
    auto state() const -> LevelProgressState {
        return completion_count > 0 ? LevelProgressState::Completed
             : attempt_count > 0    ? LevelProgressState::Attempted
                                    : LevelProgressState::NotAttempted;
    }

    std::int32_t attempt_count{};
    std::int32_t completion_count{};
    float best_completion_time_seconds{-1.f};
    KillCount best_kills{};
};
}
