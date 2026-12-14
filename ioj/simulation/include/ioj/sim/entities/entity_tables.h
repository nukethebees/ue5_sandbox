#pragma once
#include <ioj/settings/entity_limits.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/fixed_orientations_table.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/motion_table.h>
#include <ioj/sim/entities/stationary_locations_table.h>
#include <ioj/sim/entities/team_table.h>
#include <ioj/sim/entities/turning_orientations_table.h>
#include <ioj/sim/tasks/executor_table.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct FighterEntityData;
struct CapitalEntityData;
struct TurretEntityData;
struct MissileEntities;

struct EntityTables {
    static constexpr auto missing_row{std::numeric_limits<std::uint32_t>::max()};

    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource(),
                          settings::EntityLimits const& limits = {});

    auto available(EntityType type, EntityTypeSizes const& issued) const -> std::uint32_t {
        return std::min(concurrent_capacities_[type] - live_counts_[type],
                        entity_lifetime_capacities[type] - issued[type]);
    }

    auto rows() const -> std::span<std::uint32_t const> { return rows_by_id_; }
    auto rows(EntityType type) const -> std::span<std::uint32_t const> {
        return rows().subspan(entity_identity_offsets[type], entity_lifetime_capacities[type]);
    }

    auto teams(this auto& self) { return self.hull_teams_.values(); }
    auto teams(this auto& self, EntityType type) {
        auto const count{is_hull(type) ? entity_lifetime_capacities[type] : 0u};
        return self.teams().subspan(hull_layout.offsets[type], count);
    }

    auto healths(this auto& self) { return self.hull_health_.values(); }
    auto healths(this auto& self, EntityType type) {
        auto const count{is_hull(type) ? entity_lifetime_capacities[type] : 0u};
        return self.healths().subspan(hull_layout.offsets[type], count);
    }
    void scatter_health(EntityRuns const& batch, std::span<Health const> input);

    auto motion(this auto& self, EntityType type) {
        assert(is_moving(type));
        return self.motion_.view(self.location_offsets_[type], self.live_counts_[type]);
    }
    auto turning(this auto& self) {
        return self.turning_orientations_.view(0, self.live_counts_[EntityType::Fighter]);
    }
    auto locations(this auto& self, EntityType type) {
        if (is_moving(type)) {
            return self.motion(type).view_locations().resolve();
        }
        assert(is_stationary(type));
        return self.stationary_locations_
            .view(self.location_offsets_[type], self.live_counts_[type])
            .view_locations()
            .resolve();
    }
    auto orientations(this auto& self, EntityType type) {
        if (is_turning(type)) {
            return self.turning().view_current().resolve();
        }
        assert(is_fixed_orientation(type));
        return self.fixed_orientations_
            .view(self.orientation_offsets_[type], self.live_counts_[type])
            .view_orientations()
            .resolve();
    }
    void for_each_motion(this auto& self, auto visit) {
        for (auto const type : entity_type_moving_values) {
            auto const rows{self.motion(type)};
            if (!rows.is_empty()) {
                visit(rows);
            }
        }
    }

    void append(EntityType type, std::span<EntityId const> ids);

    void remove_fighters(FighterEntityData& owner,
                         std::span<EntityId const> ids,
                         std::pmr::memory_resource& scratch);
    void remove_capitals(CapitalEntityData& owner,
                         std::span<EntityId const> ids,
                         std::pmr::memory_resource& scratch);
    void remove_turrets(TurretEntityData& owner,
                        std::span<EntityId const> ids,
                        std::pmr::memory_resource& scratch);
    void remove_missiles(MissileEntities& owner,
                         std::span<EntityId const> ids,
                         std::pmr::memory_resource& scratch);
    void remove_mines(std::pmr::vector<EntityId>& mine_ids,
                      std::span<EntityId const> victims,
                      std::pmr::memory_resource& scratch);

    tasks::ExecutorTable executors;
  private:
    auto retire(EntityType type,
                std::span<EntityId const> ids,
                std::span<EntityId const> victims,
                std::pmr::memory_resource& scratch) -> std::pmr::vector<std::uint32_t>;

    // Aligned tables share live counts. Offsets select fixed ranges within each allocation.
    EntityTypeSizes concurrent_capacities_;
    EntityTypeSizes live_counts_{};
    EntityTypeSizes location_offsets_{};
    EntityTypeSizes orientation_offsets_{};
    MotionTable motion_;
    StationaryLocationsTable stationary_locations_;
    TurningOrientationsTable turning_orientations_;
    FixedOrientationsTable fixed_orientations_;
    HealthTable hull_health_;
    TeamTable hull_teams_;
    std::pmr::vector<std::uint32_t> rows_by_id_;
};
} // namespace ioj::sim
