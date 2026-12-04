#pragma once

#include <ioj/levels/team.h>
#include <ioj/math_types.h>

namespace ioj::sim {
struct BeamSegment {
    Vector3f start;
    Vector3f end;
    Team team;
    float radius{};
};
}
