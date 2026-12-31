#pragma once

#include <ioj/duration.h>
#include <ioj/levels/level_definition.h>
#include <ioj/sim/levels/level_sim_init_data.h>

namespace ioj::levels {

auto compile_timer_duration(Duration duration, Frequency tick_rate) -> sim::TimerTicks;
void compile_level(LevelDefinition const& level, sim::LevelSimInitData& output);
} // namespace ioj::levels
