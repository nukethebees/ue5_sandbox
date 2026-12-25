#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_identity_layout.h>

namespace ioj::sim {

static_assert(entity_identity_capacity <= EntityId::index_layout.value_mask);

}
