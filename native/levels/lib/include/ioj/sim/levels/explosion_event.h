#pragma once
#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_type.h>

namespace ioj::sim {
struct ExplosionEvent {
    Vector3f location;
    BlastKind configuration;
};
}
