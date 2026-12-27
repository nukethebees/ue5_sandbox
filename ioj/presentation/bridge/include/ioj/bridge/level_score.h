#pragma once

#include <ioj/profiles/score_record.h>

#include <optional>

namespace ioj::sim {
struct LevelSim;
struct LevelResult;
}

namespace ioj::bridge {
auto make_level_score(sim::LevelSim const& simulation, sim::LevelResult const& result)
    -> std::optional<profiles::ScoreRecord>;
}
