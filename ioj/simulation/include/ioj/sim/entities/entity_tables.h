#pragma once
#include <ioj/settings/entity_limits.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_partitioned_table.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/entities/team_table.h>
#include <ioj/sim/tasks/executor_table.h>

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

    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource(),
                          settings::EntityLimits const& limits = {});

    auto available(EntityType type, EntityLedger const& ledger) const -> std::uint32_t;

    // Lifetime ID lookups.
    auto rows() const -> std::span<std::uint32_t const> { return ids_to_dense_row_indices_; }
    auto rows(EntityType type) const -> std::span<std::uint32_t const> {
        return rows().subspan(entity_identity_offsets[type], entity_lifetime_capacities[type]);
    }

    auto& executors(this auto& self) { return self.executors_; }
    auto teams(this auto& self) { return self.teams_.values(); }
    auto& healths(this auto& self) { return self.healths_; }

    // Spatial columns indexed by dense row within each kind's chunk.
    auto motion(this auto& self, EntityType type) {
        assert(is_moving(type));
        return self.motion_.view(type);
    }
    auto turning(this auto& self, EntityType type) {
        assert(is_turning(type));
        return self.turning_orientations_.view(type);
    }
    auto locations(this auto& self, EntityType type) {
        if (is_moving(type)) {
            return self.motion(type).locations();
        }
        return self.stationary_locations_.view(type).locations();
    }
    auto orientations(this auto& self, EntityType type) {
        if (is_turning(type)) {
            return self.turning(type).current();
        }
        assert(is_fixed_orientation(type));
        return self.fixed_orientations_.view(type).orientations();
    }
    // Dense row to lifetime ID, per kind.
    auto ids(EntityType type) const -> std::span<EntityId const> {
        return ids_by_row_.view(type).entity_ids();
    }

    // Append a nonempty batch of newly issued lifetime IDs. Only mines and missiles omit health.
    void append(EntityType type, std::uint32_t first_index, std::uint32_t count);
    void append(EntityType type, std::uint32_t first_index, std::span<Health const> healths);
    void append(EntityType type, std::uint32_t first_index, std::uint32_t count, Health health);

    // Victims may be empty. Otherwise, IDs must be unique, live and of one entity type.
    // The span must not alias this table's storage.
    void remove(std::span<EntityId const> victims);

    void update_orientations();
    void integrate_motion(float dt);

  private:
    void append_spatial(EntityType type, std::uint32_t first_index, std::uint32_t count);

    // Lifetime ID slots.
    tasks::ExecutorTable executors_;
    std::pmr::vector<std::uint32_t> ids_to_dense_row_indices_;

    // Health grows by lifetime ordinal within each health-bearing type.
    HealthTable healths_;

    // Fixed lifetime slots indexed by team_agent_index(id).
    TeamTable teams_;

    // Dense rows within fixed-capacity chunks for each kind.
    MotionTable motion_;
    StationaryLocationsTable stationary_locations_;
    TurningOrientationsTable turning_orientations_;
    FixedOrientationsTable fixed_orientations_;
    EntityIdTable ids_by_row_;
};
} // namespace ioj::sim
