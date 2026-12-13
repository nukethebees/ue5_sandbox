#pragma once

#include <ioj/sim/time/sim_clock.h>

namespace ioj::sim::tests {
inline void advance_to(SimClock& clock, SimulationPhase const phase) {
    while (clock.phase() != phase) {
        clock.transition_to(cycle_next(clock.phase()));
    }
}
}
