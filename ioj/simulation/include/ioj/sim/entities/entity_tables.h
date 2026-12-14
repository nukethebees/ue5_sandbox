#pragma once
#include <ioj/settings/entity_limits.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_partitioned_table.h>
#include <ioj/sim/entities/health_table.h>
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
    auto rows() const -> std::span<std::uint32_t const> { return rows_by_id_; }
    auto rows(EntityType type) const -> std::span<std::uint32_t const> {
        return rows().subspan(entity_identity_offsets[type], entity_lifetime_capacities[type]);
    }

    auto teams(this auto& self) { return self.teams_.values(); }
    auto healths(this auto& self) { return self.healths_.values(); }

    // Spatial columns indexed by dense row within each kind's chunk.
    auto motion(this auto& self, EntityType type) {
        assert(is_moving(type));
        return self.motion_.view(type);
    }
    auto turning(this auto& self) { return self.turning_orientations_.view(EntityType::Fighter); }
    auto locations(this auto& self, EntityType type) {
        if (is_moving(type)) {
            return self.motion(type).view_locations().resolve();
        }
        assert(is_stationary(type));
        return self.stationary_locations_.view(type).view_locations().resolve();
    }
    auto orientations(this auto& self, EntityType type) {
        if (is_turning(type)) {
            return self.turning().view_current().resolve();
        }
        assert(is_fixed_orientation(type));
        return self.fixed_orientations_.view(type).view_orientations().resolve();
    }
    void for_each_motion(this auto& self, auto visit) {
        for (auto const type : entity_type_moving_values) {
            auto const rows{self.motion(type)};
            if (!rows.is_empty()) {
                visit(rows);
            }
        }
    }

    // Dense row to lifetime ID, per kind.
    auto ids(EntityType type) const -> std::span<EntityId const> { return ids_by_row_[type]; }

    void append(EntityType type, std::span<EntityId const> ids);
    void remove(std::span<EntityId const> victims);

  private:
    auto valid_removals(std::span<EntityId const> victims) const -> bool;
    template <EntityType Type>
    void remove_kind(std::span<EntityId const> victims);

  public:
    // Lifetime ID slots.
    tasks::ExecutorTable executors;
  private:
    std::pmr::vector<std::uint32_t> rows_by_id_;

    // Lifetime ID slots for team agents, indexed by team_agent_index(id).
    HealthTable healths_;
    TeamTable teams_;

    // Dense rows within fixed-capacity chunks for each kind.
    MotionTable motion_;
    StationaryLocationsTable stationary_locations_;
    TurningOrientationsTable turning_orientations_;
    FixedOrientationsTable fixed_orientations_;

    // One dense ID vector per kind.
    EnumArray<std::pmr::vector<EntityId>, EntityType> ids_by_row_;
};
} // namespace ioj::sim
