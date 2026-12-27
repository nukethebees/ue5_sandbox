#pragma once

#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/sim_tick.h>

namespace ioj::sim {
struct LevelResult {
    SimTick tick;
    RunOutcome outcome;
};
}
