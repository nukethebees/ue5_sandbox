#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/levels/team.h"
#include "ioj/quaternion4fs.h"
#include "ioj/sim/entities/entity_type.h"
#include "ioj/sim/entities/health.h"
#include "ioj/sim/levels/level_entity_ref.h"
#include "ioj/sim/levels/level_event_count.h"
#include "ioj/single_allocation/column_types.h"
#include "ioj/single_allocation/compact_view.h"
#include "ioj/single_allocation/layout.h"
#include "ioj/single_allocation/operations.h"
#include "ioj/single_allocation/view.h"
#include "ioj/soa/storage.h"
#include "ioj/vectors3f.h"

#include <cstddef>
#include <cstdint>
namespace ioj::sim {
namespace level_spawn_groups {
struct Schema;
struct View;
struct ConstView;
struct CompactView;
struct CompactConstView;
using soa_storage_detail::ColumnReceiver;
using Columns = soa_storage_detail::SchemaColumns<EntityType, std::int32_t, LevelEventCount>;
using Pointers = Columns::pointers;
struct Schema
    : soa_storage_detail::ViewTypes<View, ConstView, CompactView, CompactConstView, Columns> {
    auto types(this ColumnReceiver auto&& self) { return Columns::column<0>(self); }
    auto offsets(this ColumnReceiver auto&& self) { return Columns::column<1>(self); }
    auto counts(this ColumnReceiver auto&& self) { return Columns::column<2>(self); }
};
struct ConstView : soa_storage_detail::ResolvedView<Schema, true> {
    using implementation_type::implementation_type;
};
struct View
    : soa_storage_detail::ViewRowOperations<View, soa_storage_detail::ResolvedView<Schema, false>> {
    using implementation_type::implementation_type;
};
struct Layout : Pointers::apply<single_allocation_layout::ColumnLayouts> {
    static constexpr std::size_t types_column{0ULL};
    static constexpr std::size_t offsets_column{1ULL};
    static constexpr std::size_t counts_column{2ULL};
    template <typename Columns, typename Func>
    static auto with_columns(Columns const& source, Func&& func) {
        return func(source.types(), source.offsets(), source.counts());
    }
};
struct CompactConstView : soa_storage_detail::CompactView<Schema, Layout, true> {
    using implementation_type::implementation_type;
};
static_assert(soa_storage_detail::validate_compact_view<CompactConstView>());
struct CompactView
    : soa_storage_detail::
          ViewRowOperations<CompactView, soa_storage_detail::CompactView<Schema, Layout, false>> {
    using implementation_type::implementation_type;
};
static_assert(soa_storage_detail::validate_compact_view<CompactView>());
} // namespace level_spawn_groups
// Columns (3 logical, 3 physical):
// types: ioj::sim::EntityType
// offsets: std::int32_t
// counts: ioj::sim::LevelEventCount
struct LevelSpawnGroups
    : soa_storage_detail::OwnerRowOperations<
          LevelSpawnGroups,
          soa::Owner<level_spawn_groups::CompactView, level_spawn_groups::CompactConstView>> {
    using implementation_type::implementation_type;
};
namespace level_capital_spawn_events {
struct Schema;
struct View;
struct ConstView;
struct CompactView;
struct CompactConstView;
using soa_storage_detail::ColumnReceiver;
using Columns =
    soa_storage_detail::SchemaColumns<LevelEntityRef,
                                      soa_storage_detail::NestedColumn<vectors3f::Schema>,
                                      soa_storage_detail::NestedColumn<quaternion4fs::Schema>,
                                      Team,
                                      ::ioj::sim::Health,
                                      ioj::NonNegativeFinite<float>,
                                      ioj::NonNegativeFinite<float>>;
using Pointers = Columns::pointers;
struct Schema
    : soa_storage_detail::ViewTypes<View, ConstView, CompactView, CompactConstView, Columns> {
    auto entity_indices(this ColumnReceiver auto&& self) { return Columns::column<0>(self); }
    auto locations(this ColumnReceiver auto&& self) { return Columns::column<1>(self); }
    auto rotations(this ColumnReceiver auto&& self) { return Columns::column<2>(self); }
    auto teams(this ColumnReceiver auto&& self) { return Columns::column<3>(self); }
    auto healths(this ColumnReceiver auto&& self) { return Columns::column<4>(self); }
    auto initial_fighter_spawn_delays(this ColumnReceiver auto&& self) {
        return Columns::column<5>(self);
    }
    auto fighter_spawn_cooldowns(this ColumnReceiver auto&& self) {
        return Columns::column<6>(self);
    }
};
struct ConstView : soa_storage_detail::ResolvedView<Schema, true> {
    using implementation_type::implementation_type;
};
struct View
    : soa_storage_detail::ViewRowOperations<View, soa_storage_detail::ResolvedView<Schema, false>> {
    using implementation_type::implementation_type;
};
struct Layout : Pointers::apply<single_allocation_layout::ColumnLayouts> {
    static constexpr std::size_t entity_indices_column{0ULL};
    static constexpr std::size_t locations_xs_column{1ULL};
    static constexpr std::size_t locations_ys_column{2ULL};
    static constexpr std::size_t locations_zs_column{3ULL};
    static constexpr std::size_t rotations_xs_column{4ULL};
    static constexpr std::size_t rotations_ys_column{5ULL};
    static constexpr std::size_t rotations_zs_column{6ULL};
    static constexpr std::size_t rotations_ws_column{7ULL};
    static constexpr std::size_t teams_column{8ULL};
    static constexpr std::size_t healths_column{9ULL};
    static constexpr std::size_t initial_fighter_spawn_delays_column{10ULL};
    static constexpr std::size_t fighter_spawn_cooldowns_column{11ULL};
    template <typename Columns, typename Func>
    static auto with_columns(Columns const& source, Func&& func) {
        auto const& locations_view{source.locations()};
        auto const& rotations_view{source.rotations()};
        return func(source.entity_indices(),
                    locations_view.xs(),
                    locations_view.ys(),
                    locations_view.zs(),
                    rotations_view.xs(),
                    rotations_view.ys(),
                    rotations_view.zs(),
                    rotations_view.ws(),
                    source.teams(),
                    source.healths(),
                    source.initial_fighter_spawn_delays(),
                    source.fighter_spawn_cooldowns());
    }
};
struct CompactConstView : soa_storage_detail::CompactView<Schema, Layout, true> {
    using implementation_type::implementation_type;
};
static_assert(soa_storage_detail::validate_compact_view<CompactConstView>());
struct CompactView
    : soa_storage_detail::
          ViewRowOperations<CompactView, soa_storage_detail::CompactView<Schema, Layout, false>> {
    using implementation_type::implementation_type;
};
static_assert(soa_storage_detail::validate_compact_view<CompactView>());
} // namespace level_capital_spawn_events
// Columns (7 logical, 12 physical):
// entity_indices: ioj::sim::LevelEntityRef
// locations: Vector3f (3 x float)
// rotations: ioj::Quaternion4f (4 x float)
// teams: ioj::Team
// healths: ::ioj::sim::Health
// initial_fighter_spawn_delays: ioj::NonNegativeFinite<float>
// fighter_spawn_cooldowns: ioj::NonNegativeFinite<float>
struct LevelCapitalSpawnEvents
    : soa_storage_detail::OwnerRowOperations<
          LevelCapitalSpawnEvents,
          soa::Owner<level_capital_spawn_events::CompactView,
                     level_capital_spawn_events::CompactConstView>> {
    using implementation_type::implementation_type;
};
namespace level_turret_spawn_events {
struct Schema;
struct View;
struct ConstView;
struct CompactView;
struct CompactConstView;
using soa_storage_detail::ColumnReceiver;
using Columns =
    soa_storage_detail::SchemaColumns<LevelEntityRef,
                                      soa_storage_detail::NestedColumn<vectors3f::Schema>,
                                      soa_storage_detail::NestedColumn<quaternion4fs::Schema>,
                                      Team,
                                      ::ioj::sim::Health,
                                      ioj::NonNegative<std::int32_t>>;
using Pointers = Columns::pointers;
struct Schema
    : soa_storage_detail::ViewTypes<View, ConstView, CompactView, CompactConstView, Columns> {
    auto entity_indices(this ColumnReceiver auto&& self) { return Columns::column<0>(self); }
    auto locations(this ColumnReceiver auto&& self) { return Columns::column<1>(self); }
    auto rotations(this ColumnReceiver auto&& self) { return Columns::column<2>(self); }
    auto teams(this ColumnReceiver auto&& self) { return Columns::column<3>(self); }
    auto healths(this ColumnReceiver auto&& self) { return Columns::column<4>(self); }
    auto laser_damages(this ColumnReceiver auto&& self) { return Columns::column<5>(self); }
};
struct ConstView : soa_storage_detail::ResolvedView<Schema, true> {
    using implementation_type::implementation_type;
};
struct View
    : soa_storage_detail::ViewRowOperations<View, soa_storage_detail::ResolvedView<Schema, false>> {
    using implementation_type::implementation_type;
};
struct Layout : Pointers::apply<single_allocation_layout::ColumnLayouts> {
    static constexpr std::size_t entity_indices_column{0ULL};
    static constexpr std::size_t locations_xs_column{1ULL};
    static constexpr std::size_t locations_ys_column{2ULL};
    static constexpr std::size_t locations_zs_column{3ULL};
    static constexpr std::size_t rotations_xs_column{4ULL};
    static constexpr std::size_t rotations_ys_column{5ULL};
    static constexpr std::size_t rotations_zs_column{6ULL};
    static constexpr std::size_t rotations_ws_column{7ULL};
    static constexpr std::size_t teams_column{8ULL};
    static constexpr std::size_t healths_column{9ULL};
    static constexpr std::size_t laser_damages_column{10ULL};
    template <typename Columns, typename Func>
    static auto with_columns(Columns const& source, Func&& func) {
        auto const& locations_view{source.locations()};
        auto const& rotations_view{source.rotations()};
        return func(source.entity_indices(),
                    locations_view.xs(),
                    locations_view.ys(),
                    locations_view.zs(),
                    rotations_view.xs(),
                    rotations_view.ys(),
                    rotations_view.zs(),
                    rotations_view.ws(),
                    source.teams(),
                    source.healths(),
                    source.laser_damages());
    }
};
struct CompactConstView : soa_storage_detail::CompactView<Schema, Layout, true> {
    using implementation_type::implementation_type;
};
static_assert(soa_storage_detail::validate_compact_view<CompactConstView>());
struct CompactView
    : soa_storage_detail::
          ViewRowOperations<CompactView, soa_storage_detail::CompactView<Schema, Layout, false>> {
    using implementation_type::implementation_type;
};
static_assert(soa_storage_detail::validate_compact_view<CompactView>());
} // namespace level_turret_spawn_events
// Columns (6 logical, 11 physical):
// entity_indices: ioj::sim::LevelEntityRef
// locations: Vector3f (3 x float)
// rotations: ioj::Quaternion4f (4 x float)
// teams: ioj::Team
// healths: ::ioj::sim::Health
// laser_damages: ioj::NonNegative<std::int32_t>
struct LevelTurretSpawnEvents
    : soa_storage_detail::OwnerRowOperations<
          LevelTurretSpawnEvents,
          soa::Owner<level_turret_spawn_events::CompactView,
                     level_turret_spawn_events::CompactConstView>> {
    using implementation_type::implementation_type;
};
} // namespace ioj::sim
