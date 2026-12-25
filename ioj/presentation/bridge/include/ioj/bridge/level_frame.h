#pragma once

#include <ioj/bridge/display_rows.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/settings/entity_limits.h>
#include <ioj/vectors3f.h>

#include <string_view>

namespace ioj::levels {
class LevelDefinition;
struct LaunchOptions;
}
namespace ioj::sim {
struct LevelSim;
}
namespace ioj::bridge {
auto make_level_presentation_setup(levels::LevelDefinition const& definition,
                                   std::string_view source_path,
                                   levels::LaunchOptions const& options)
    -> presentation::LevelPresentationSetup;
auto level_init(presentation::LevelPresentationSetup const& setup, sim::LevelSim const& level)
    -> presentation::LevelInit;
// Keep gathered columns alive until the host has consumed the frame.
struct LevelFrameStorage {
    explicit LevelFrameStorage(settings::EntityLimits const& limits);

    TeamAgentDisplayRows capitals;
    TeamAgentDisplayRows fighters;
    TeamAgentDisplayRows turrets;
    Vectors3f fighter_aim;
    Vectors3f missile_directions;
};
auto level_frame(sim::LevelSim const& level, LevelFrameStorage& storage)
    -> presentation::LevelFrame;
}
