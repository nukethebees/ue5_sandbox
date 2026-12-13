#pragma once
#include <ioj/enum_array.h>
#include <ioj/sim/entities/dense_order.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/spatial_columns.h>
#include <ioj/sim/tasks/executor_table.h>

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct FighterEntityData;
struct CapitalEntityData;
struct TurretEntityData;
struct MissileEntities;
struct MineEntities;

struct EntityTables {
    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : executors{memory}
        , motion_{make_enum_array<EntityType>([&memory] { return Motion{memory}; })}
        , stationary_{make_enum_array<EntityType>([&memory] { return Vectors3f{memory}; })}
        , turning_{memory}
        , fixed_{make_enum_array<EntityType>([&memory] { return Quaternion4fs{memory}; })}
        , health_{memory}
        , dense_{make_enum_array<EntityType>([&memory] { return DenseOrder{memory}; })} {
        health_.set_num(health_layout.capacity);
    }

    auto health(this auto& self, EntityId id) -> decltype(auto) {
        assert(is_entity_identity_offset(id) && is_hull(id.entity_type()));
        return self.health_.values()[health_layout.offsets[id.entity_type()] + id.index()];
    }
    auto healths(this auto& self, EntityType type) {
        auto const count{is_hull(type) ? entity_lifetime_capacities[type] : 0u};
        return self.health_.values().subspan(health_layout.offsets[type], count);
    }
    void scatter_health(EntityRuns const& batch, std::span<Health const> input);

    auto motion(this auto& self, EntityType type) {
        assert(is_moving(type));
        return self.motion_[type].view();
    }
    auto turning(this auto& self) { return self.turning_.view(); }
    auto locations(this auto& self, EntityType type) {
        if (is_moving(type)) {
            return self.motion(type).view_locations().resolve();
        }
        assert(is_stationary(type));
        return self.stationary_[type].view().resolve();
    }
    auto orientations(this auto& self, EntityType type) {
        if (is_turning(type)) {
            return self.turning().view_current().resolve();
        }
        assert(is_fixed_orientation(type));
        return self.fixed_[type].view().resolve();
    }
    void for_each_motion(this auto& self, auto visit) {
        for (auto const type : entity_type_moving_values) {
            auto const rows{self.motion(type)};
            if (!rows.is_empty()) {
                visit(rows);
            }
        }
    }

    auto contains(EntityId id) const -> bool {
        return id.is_valid() && id.entity_type() != EntityType::PlayerShip &&
               dense_[id.entity_type()].contains(id);
    }
    auto location(EntityId id) const -> Vector3f {
        auto const type{id.entity_type()};
        return dense_[type].get(id, locations(type));
    }
    auto velocity(EntityId id) const -> Vector3f {
        auto const type{id.entity_type()};
        return dense_[type].get(id, motion(type).view_velocities().resolve());
    }
    auto orientation(EntityId id) const -> Quaternion4f {
        auto const type{id.entity_type()};
        return dense_[type].get(id, orientations(type));
    }
    void set_location(EntityId id, Vector3f location) {
        auto const type{id.entity_type()};
        dense_[type].set(id, locations(type), location);
    }
    void set_orientation(EntityId id, Quaternion4f orientation) {
        auto const type{id.entity_type()};
        dense_[type].set(id, orientations(type), orientation);
    }

    void add_defaulted(EntityRuns const& batch);
    void remove(EntityRuns const& batch,
                FighterEntityData& fighters,
                CapitalEntityData& capitals,
                TurretEntityData& turrets,
                MissileEntities& missiles,
                MineEntities& mines,
                std::pmr::memory_resource& scratch);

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

    void for_each_present(EntityTypeRun const& run, auto visit) const {
        auto const& index{dense_[run.type]};
        auto const count{static_cast<std::uint32_t>(run.ids.size())};
        for (std::uint32_t i{}; i < count; ++i) {
            auto const id{run.ids[i]};
            if (index.contains(id)) {
                visit(i, id);
            }
        }
    }

    template <typename T>
    auto bind_missile_column(std::span<T> column) const {
        return dense_[EntityType::Missile].bind(column);
    }

    auto bind_mine_triggers(std::span<std::uint8_t> flags) const {
        return dense_[EntityType::Mine].bind(flags);
    }

    void for_each_removed_fighter(std::span<EntityId const> ids,
                                  std::span<std::uint8_t const> launched,
                                  auto visit) const {
        auto const from_carrier{dense_[EntityType::Fighter].bind(launched)};
        for (auto const id : ids) {
            visit(id, from_carrier(id));
        }
    }

    void gather_motion(EntityTypeRun const& run,
                       vectors3f::View locations,
                       vectors3f::View velocities,
                       std::span<std::uint8_t> found) const;
    void scatter_motion(EntityRuns const& batch,
                        vectors3f::ConstView locations,
                        vectors3f::ConstView velocities);

    void gather_orientations(EntityTypeRun const& run, quaternion4fs::View output) const;
    void scatter_orientations(EntityRuns const& batch, quaternion4fs::ConstView input);

    tasks::ExecutorTable executors;
  private:
    static constexpr auto health_layout{[] {
        struct HealthLayout {
            EntityTypeSizes offsets{};
            std::uint32_t capacity{};
        };
        HealthLayout layout;
        for (auto const type : entity_type_hull_values) {
            layout.offsets[type] = layout.capacity;
            layout.capacity += entity_lifetime_capacities[type];
        }
        return layout;
    }()};

    void add_fighters(std::span<EntityId const> ids);
    void add_capitals(std::span<EntityId const> ids);
    void add_turrets(std::span<EntityId const> ids);
    void add_missiles(std::span<EntityId const> ids);
    void add_mines(std::span<EntityId const> ids);

    EnumArray<Motion, EntityType> motion_;
    EnumArray<Vectors3f, EntityType> stationary_;
    TurningOrientations turning_;
    EnumArray<Quaternion4fs, EntityType> fixed_;
    HealthTable health_;
    // Each type's add/remove functions select which columns share its simulation owner's order.
    EnumArray<DenseOrder, EntityType> dense_;
};
} // namespace ioj::sim
