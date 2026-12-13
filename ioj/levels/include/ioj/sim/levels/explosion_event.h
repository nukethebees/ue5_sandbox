#pragma once
#include <ioj/math_types.h>
#include <ioj/sim/levels/blast_kind.h>

namespace ioj::sim {
struct ExplosionEvent {
    Vector3f location;
    BlastKind configuration;
};
}
