#pragma once
#include <ioj/enum_array.h>
#include <ioj/sim/entities/dense_order.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/simulation_tables.h>
#include <ioj/sim/tasks/executor_table.h>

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
        , storage_{.motion{memory},
                   .stationary{memory},
                   .turning{memory},
                   .fixed{memory},
                   .health{memory},
                   .teams{memory}}
        , dense_{make_enum_array<EntityType>([&memory] { return DenseOrder{memory}; })} {}

    auto health(this auto& self, EntityId id) -> decltype(auto) {
        return self.storage_.health.get(id);
    }
    auto team(EntityId id) const -> Team { return storage_.teams.get(id); }
    auto healths(this auto& self) -> auto& { return self.storage_.health; }
    auto teams(this auto& self) -> auto& { return self.storage_.teams; }

    auto motion(this auto& self, EntityType type) {
        return self.storage_.motion.block(type).view();
    }
    auto turning(this auto& self) { return self.storage_.turning.view(); }
    auto locations(this auto& self, EntityType type) {
        if (is_moving(type)) {
            return self.motion(type).view_locations().resolve();
        }
        return self.storage_.stationary.block(type).view().resolve();
    }
    auto orientations(this auto& self, EntityType type) {
        if (is_turning(type)) {
            return self.turning().view_current().resolve();
        }
        return self.storage_.fixed.block(type).view().resolve();
    }
    void for_each_motion(this auto& self, auto visit) {
        self.storage_.motion.for_each_block(visit);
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
        auto const team_for{storage_.teams.bind(EntityType::Fighter)};
        for (auto const id : ids) {
            visit(team_for(id), from_carrier(id));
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
    void add_hulls(EntityType type, std::span<EntityId const> ids);
    void add_fighters(std::span<EntityId const> ids);
    void add_capitals(std::span<EntityId const> ids);
    void add_turrets(std::span<EntityId const> ids);
    void add_missiles(std::span<EntityId const> ids);
    void add_mines(std::span<EntityId const> ids);

    SimulationTables storage_;
    // Each type's add/remove functions select which columns share its simulation owner's order.
    EnumArray<DenseOrder, EntityType> dense_;
};
} // namespace ioj::sim
