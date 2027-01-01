#pragma once

#include <ioj/presentation/level_frame.h>

namespace ioj::sim {
struct LevelSim;
}
namespace ioj::bridge {
auto level_frame(sim::LevelSim const& level) -> presentation::LevelFrame;
}
