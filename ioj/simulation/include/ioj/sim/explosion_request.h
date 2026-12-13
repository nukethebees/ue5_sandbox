#pragma once

#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/levels/blast_kind.h>

namespace ioj::sim {
// Preserve attribution after the projectile has been removed.
struct ExplosionRequest {
    Vector3f location;
    BlastKind configuration;
    EntityId instigator{};
};
}
