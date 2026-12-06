#pragma once

#include <ioj/settings/team_colours.h>
#include <ioj/team_array.h>

#include <SandboxCoreEngine/ColourConversion.h>

namespace ioj {
inline auto make_team_colour_cache(settings::TeamColours const& colours)
    -> TeamArray<FLinearColor> {
    TeamArray<FLinearColor> result;
    result[Team::White] = to_linear_colour(colours.white);
    result[Team::Red] = to_linear_colour(colours.red);
    result[Team::Green] = to_linear_colour(colours.green);
    result[Team::Blue] = to_linear_colour(colours.blue);
    result[Team::Magenta] = to_linear_colour(colours.magenta);
    result[Team::Yellow] = to_linear_colour(colours.yellow);
    return result;
}

inline auto team_colour(settings::TeamColours const& colours, Team team) -> FLinearColor {
    auto const palette{make_team_colour_cache(colours)};
    return palette[team];
}
}
