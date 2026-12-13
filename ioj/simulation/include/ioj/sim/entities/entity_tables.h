#pragma once
#include <ioj/settings/entity_limits.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/motion.h>
#include <ioj/sim/entities/team_table.h>
#include <ioj/sim/entities/turning_orientations.h>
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
struct MineEntities;

struct EntityTables {
    static constexpr auto missing_row{std::numeric_limits<std::uint32_t>::max()};

    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource(),
                          settings::EntityLimits const& limits = {});

    auto available(EntityType type, EntityTypeSizes const& issued) const -> std::uint32_t {
        return std::min(capacities_[type] - sizes_[type],
                        entity_lifetime_capacities[type] - issued[type]);
    }

    auto rows() const -> std::span<std::uint32_t const> { return rows_; }
    auto rows(EntityType type) const -> std::span<std::uint32_t const> {
        return rows().subspan(entity_identity_offsets[type], entity_lifetime_capacities[type]);
    }

    auto teams(this auto& self) { return self.teams_.values(); }
    auto teams(this auto& self, EntityType type) {
        auto const count{is_hull(type) ? entity_lifetime_capacities[type] : 0u};
        return self.teams().subspan(hull_layout.offsets[type], count);
    }

    auto healths(this auto& self) { return self.health_.values(); }
    auto healths(this auto& self, EntityType type) {
        auto const count{is_hull(type) ? entity_lifetime_capacities[type] : 0u};
        return self.healths().subspan(hull_layout.offsets[type], count);
    }
    void scatter_health(EntityRuns const& batch, std::span<Health const> input);

    auto motion(this auto& self, EntityType type) {
        assert(is_moving(type));
        return self.motion_.view(self.location_offsets_[type], self.sizes_[type]);
    }
    auto turning(this auto& self) {
        return self.turning_.view(0, self.sizes_[EntityType::Fighter]);
    }
    auto locations(this auto& self, EntityType type) {
        if (is_moving(type)) {
            return self.motion(type).view_locations().resolve();
        }
        assert(is_stationary(type));
        return self.stationary_.view(self.location_offsets_[type], self.sizes_[type]).resolve();
    }
    auto orientations(this auto& self, EntityType type) {
        if (is_turning(type)) {
            return self.turning().view_current().resolve();
        }
        assert(is_fixed_orientation(type));
        return self.fixed_.view(self.orientation_offsets_[type], self.sizes_[type]).resolve();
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
    void remove_mines(MineEntities& owner,
                      std::span<EntityId const> ids,
                      std::pmr::memory_resource& scratch);

    tasks::ExecutorTable executors;
  private:
    void retire(EntityType type,
                auto& owner,
                std::span<EntityId const> victims,
                std::pmr::memory_resource& scratch);

    // Aligned tables share live sizes. Offsets select fixed ranges within each allocation.
    EntityTypeSizes capacities_;
    EntityTypeSizes sizes_{};
    EntityTypeSizes location_offsets_{};
    EntityTypeSizes orientation_offsets_{};
    Motion motion_;
    Vectors3f stationary_;
    TurningOrientations turning_;
    Quaternion4fs fixed_;
    HealthTable health_;
    TeamTable teams_;
    std::pmr::vector<std::uint32_t> rows_;
};
} // namespace ioj::sim
