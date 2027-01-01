#pragma once

#include <ioj/presentation/color4f.h>
#include <ioj/team_array.h>

namespace ioj::presentation {
struct EntityOverlayTeamColours {
    TeamArray<Color4f> capital_ship{Color4f{1.f, 0.f, 1.f, 1.f}};
    TeamArray<Color4f> fighter{Color4f{1.f, 0.f, 1.f, 1.f}};
    TeamArray<Color4f> turret{Color4f{1.f, 0.f, 1.f, 1.f}};
};
}
