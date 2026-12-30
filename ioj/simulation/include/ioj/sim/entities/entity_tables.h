#pragma once
#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_id_columns.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/fixed_orientations_columns.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/entities/motion_columns.h>
#include <ioj/sim/entities/stationary_locations_columns.h>
#include <ioj/sim/entities/team_table.h>
#include <ioj/sim/entities/turning_orientations_columns.h>
#include <ioj/sim/tasks/executor_table.h>
#include <ioj/sim/vector_projections.h>

#include <cassert>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class EntityLedger;

struct EntityTables {
    static constexpr auto missing_row{std::numeric_limits<std::uint32_t>::max()};

    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource());

    auto available(EntityType type, EntityLedger const& ledger) const noexcept -> std::uint32_t;

    // Lifetime ID lookups.
    auto rows() const noexcept -> std::span<std::uint32_t const> {
        return ids_to_dense_row_indices_;
    }
    auto rows(EntityType type) const noexcept -> std::span<std::uint32_t const> {
        return rows().subspan(entity_identity_offsets[type], entity_lifetime_capacities[type]);
    }

    auto& executors(this auto& self) noexcept { return self.executors_; }
    auto& teams(this auto& self) noexcept { return self.teams_; }
    auto& healths(this auto& self) noexcept { return self.healths_; }

    // Each type's spatial columns share the dense row order of its IDs.
    auto& motion(this auto& self, EntityType type) noexcept {
        assert(is_moving(type));
        return self.motion_[type];
    }
    auto& turning(this auto& self, EntityType type) noexcept {
        assert(is_turning(type));
        return self.turning_orientations_[type];
    }
    auto locations(this auto& self, EntityType type) noexcept {
        if (is_moving(type)) {
            return sim::locations(self.motion_[type]);
        }

        return sim::locations(self.stationary_locations_[type]);
    }
    auto orientations(this auto& self, EntityType type) noexcept {
        if (is_turning(type)) {
            return current(self.turning_orientations_[type]);
        }

        assert(is_fixed_orientation(type));
        return sim::orientations(self.fixed_orientations_[type]);
    }
    // Dense row to lifetime ID, per kind.
    auto ids(EntityType type) const noexcept -> std::span<EntityId const> {
        auto const& ids{ids_by_row_[type]};
        return {ids.entity_ids(), ids.size()};
    }

    // Append a nonempty batch of newly issued lifetime IDs. Only mines and missiles omit health.
    // The caller must initialise all new spatial fields before the rows are read or moved.
    void append(EntityType type, std::uint32_t first_index, std::uint32_t count) noexcept;
    void append(EntityType type,
                std::uint32_t first_index,
                std::span<Health const> healths) noexcept;
    void append(EntityType type,
                std::uint32_t first_index,
                std::uint32_t count,
                Health health) noexcept;

    // Victims may be empty. Otherwise, IDs must be unique, live and of one entity type.
    // The span must not alias this table's storage.
    void remove(std::span<EntityId const> victims) noexcept;

    void update_orientations();
    void integrate_motion(float dt) noexcept;

  private:
    void append_spatial(EntityType type, std::uint32_t first_index, std::uint32_t count) noexcept;

    // Lifetime ID slots.
    tasks::ExecutorTable executors_;
    std::pmr::vector<std::uint32_t> ids_to_dense_row_indices_;

    // Health and team membership grow by lifetime ordinal per type and survive removal.
    HealthTable healths_;
    TeamTable teams_;

    EnumArray<MotionColumns, EntityType> motion_;
    EnumArray<StationaryLocationsColumns, EntityType> stationary_locations_;
    EnumArray<TurningOrientationsColumns, EntityType> turning_orientations_;
    EnumArray<FixedOrientationsColumns, EntityType> fixed_orientations_;
    EnumArray<EntityIdColumns, EntityType> ids_by_row_;
};
} // namespace ioj::sim
