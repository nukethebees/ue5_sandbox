#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/levels/level_spawn_tables.h>
#include <ioj/single_allocation/compact_view.h>

namespace ioj::sim {

static_assert(entity_identity_capacity <= EntityId::index_layout.value_mask);

namespace level_spawn_groups {

static_assert(soa_storage_detail::validate_compact_view<CompactConstView>());
static_assert(soa_storage_detail::validate_compact_view<CompactView>());

}

namespace level_capital_spawn_events {

static_assert(soa_storage_detail::validate_compact_view<CompactConstView>());
static_assert(soa_storage_detail::validate_compact_view<CompactView>());

}

namespace level_turret_spawn_events {

static_assert(soa_storage_detail::validate_compact_view<CompactConstView>());
static_assert(soa_storage_detail::validate_compact_view<CompactView>());

}

}
