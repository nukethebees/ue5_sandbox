#pragma once

#include <ioj/duration.h>
#include <ioj/levels/level_definition.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_validation.h>

#include <expected>
#include <memory_resource>

namespace ioj::levels {
template <typename T>
using LevelCompilationResult = std::expected<T, LevelCompilationErrors>;

auto compile_timer_duration(Duration duration, Frequency tick_rate)
    -> LevelCompilationResult<sim::TimerTicks>;
[[nodiscard]] auto compile_level(LevelDefinition const& level,
                                 sim::LevelSimInitData& output,
                                 std::pmr::memory_resource& memory) -> LevelCompilationResult<void>;
} // namespace ioj::levels
