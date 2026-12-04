#pragma once

#include <ioj/levels/team.h>
#include <ioj/math_types.h>

namespace ioj::sim::turrets {
struct BeamSegment {
    Vector3f muzzle;
    Vector3f target;
    Team team;
};
}
