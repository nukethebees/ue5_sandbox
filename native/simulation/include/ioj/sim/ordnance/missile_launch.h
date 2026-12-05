#pragma once

#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/transform3d.h>

namespace ioj::sim::ordnance {
struct ReadyPlatform {
    EntityId launcher;
    Team team;
    Vector3d position;
    double range_squared;
};

struct MissileOrder {
    EntityId launcher;
    EntityId target;
};

struct MissileLaunch {
    EntityId launcher;
    EntityId target;
    Transform3d muzzle;
    Team team;
};
}
