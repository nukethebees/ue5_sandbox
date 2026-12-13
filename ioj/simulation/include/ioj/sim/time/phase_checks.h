#pragma once

#include <ioj/sim/time/sim_clock.h>

namespace ioj::sim {
[[nodiscard]] inline auto is_preparation_mutation_allowed(SimClock const& clock) noexcept -> bool {
    return clock.phase() == SimulationPhase::Preparation;
}

[[nodiscard]] inline auto is_removal_allowed(SimClock const& clock) noexcept -> bool {
    return clock.phase() == SimulationPhase::ResolutionCommit;
}

[[nodiscard]] inline auto is_lookup_allowed(SimClock const& clock) noexcept -> bool {
    auto const phase{clock.phase()};
    return phase >= SimulationPhase::Thinking && phase <= SimulationPhase::Resolution;
}
}
