#pragma once

#include <ioj/column_math.h>
#include <ioj/sim/beam_segment.h>
#include <ioj/sim/beams/energy_beams.h>
#include <ioj/sim/levels/level_sim.h>

#include <cstdint>
#include <vector>

namespace ioj::sim::tests {
inline auto visible_beams(LevelSim const& simulation, beams::BeamStyle style)
    -> std::vector<BeamSegment> {
    auto const rows{simulation.read_access().energy_beams().rows()};
    auto const starts{rows.view_starts().resolve()};
    auto const ends{rows.view_visible_ends().resolve()};
    std::vector<BeamSegment> segments;
    for (std::uint32_t i{}; i < rows.num(); ++i) {
        if (rows.styles()[i] == style && rows.visible()[i]) {
            segments.push_back(
                {vector_at(starts, i), vector_at(ends, i), rows.teams()[i], rows.radii()[i]});
        }
    }
    return segments;
}
}
