#pragma once

#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/rotator_types.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/health.h>

namespace ioj::sim {
struct PlayerSpatialData {
    EntityId id;
    Vector3f location{};
    Quaternion4f orientation{};
    Vector3f velocity{};
    Team team{};
    Health health{};
};
}
