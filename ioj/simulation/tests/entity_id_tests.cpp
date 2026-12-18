#include <ioj/sim/entities/entity_id.h>

#include <cstdint>

namespace ioj::sim::tests {
static_assert(sizeof(EntityId) == sizeof(std::uint32_t));
} // namespace ioj::sim::tests
