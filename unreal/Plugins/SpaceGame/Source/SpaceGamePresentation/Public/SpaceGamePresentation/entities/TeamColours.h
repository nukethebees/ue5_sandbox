#pragma once

#include <ioj/settings/presentation_styles.h>
#include <SpaceGamePresentation/entities/TestTeam.h>

#include <SandboxCore/SrgbColourConversion.h>

#include <Containers/StaticArray.h>
#include <Math/Color.h>

#include <utility>

namespace ioj {
inline constexpr int32 test_team_count{enum_count<ETestTeam>()};

template <typename T>
using TStaticTeamArray = TStaticArray<T, test_team_count>;

constexpr bool is_valid(ETestTeam const team) {
    return std::to_underlying(team) < enum_count<ETestTeam>();
}
}

struct FTeamColours {
    FTeamColours() {
        for (auto& colour : colours) {
            colour = FLinearColor{1.f, 0.f, 1.f, 1.f};
        }
    }
    auto operator[](ioj::ETestTeam team) const -> FLinearColor const& {
        return colours[std::to_underlying(team)];
    }
    auto operator[](ioj::ETestTeam team) -> FLinearColor& {
        return colours[std::to_underlying(team)];
    }
    ioj::TStaticTeamArray<FLinearColor> colours;
};

namespace ioj {
inline auto make_team_colours(settings::TeamColours const& palette) -> FTeamColours {
    FTeamColours result;
    result[ETestTeam::White] = FLinearColor{to_unreal(palette.white)};
    result[ETestTeam::Red] = FLinearColor{to_unreal(palette.red)};
    result[ETestTeam::Green] = FLinearColor{to_unreal(palette.green)};
    result[ETestTeam::Blue] = FLinearColor{to_unreal(palette.blue)};
    result[ETestTeam::Magenta] = FLinearColor{to_unreal(palette.magenta)};
    result[ETestTeam::Yellow] = FLinearColor{to_unreal(palette.yellow)};
    return result;
}
}
