#pragma once

#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/index_span.h>

namespace ioj::sim {
struct EntityTypeRun {
    EntityType type;
    IndexSpan rows;
    auto operator==(EntityTypeRun const&) const -> bool = default;
};
} // namespace ioj::sim
