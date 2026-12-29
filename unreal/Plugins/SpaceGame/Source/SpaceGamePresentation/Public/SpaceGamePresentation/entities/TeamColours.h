#pragma once

#include <ioj/levels/team.h>
#include <ioj/settings/presentation_styles.h>
#include <ioj/team_array.h>

#include <SandboxCore/SrgbColourConversion.h>

#include <Math/Color.h>

namespace ioj {
inline auto make_team_colours(settings::TeamColours const& palette) -> TeamArray<FLinearColor> {
    TeamArray<FLinearColor> result;
    result[Team::White] = FLinearColor{to_unreal(palette.white)};
    result[Team::Red] = FLinearColor{to_unreal(palette.red)};
    result[Team::Green] = FLinearColor{to_unreal(palette.green)};
    result[Team::Blue] = FLinearColor{to_unreal(palette.blue)};
    result[Team::Magenta] = FLinearColor{to_unreal(palette.magenta)};
    result[Team::Yellow] = FLinearColor{to_unreal(palette.yellow)};
    return result;
}
}
