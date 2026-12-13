#pragma once
#include <ioj/sim/entities/entity_type_runs.h>
#include <ioj/sim/entities/simulation_tables.h>
#include <ioj/sim/player/player_spatial_data.h>
#include <ioj/sim/tasks/executor_table.h>

#include <algorithm>
#include <cassert>
#include <memory_resource>
#include <span>

namespace ioj::sim {
struct EntityTables {
  private:
    auto order(this auto& self, EntityType type) -> auto& {
        assert(is_moving(type) || is_stationary(type));
        return is_moving(type) ? self.storage_.motion.block(type).order
                               : self.storage_.stationary.block(type).order;
    }
  public:
    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : executors{memory}
        , storage_{.motion{memory},
                   .stationary{memory},
                   .turning{memory},
                   .fixed{memory},
                   .health{memory},
                   .teams{memory}} {}

    auto health(this auto& self, EntityId id) -> decltype(auto) {
        return self.storage_.health.get(id);
    }
    auto team(EntityId id) const -> Team { return storage_.teams.get(id); }
    auto healths(this auto& self) -> auto& { return self.storage_.health; }
    auto teams() const -> auto const& { return storage_.teams; }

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
               order(id.entity_type()).contains(id);
    }
    auto location(EntityId id) const -> Vector3f {
        auto const type{id.entity_type()};
        return order(type).get(id, locations(type));
    }
    auto velocity(EntityId id) const -> Vector3f {
        auto const type{id.entity_type()};
        return order(type).get(id, motion(type).view_velocities().resolve());
    }
    auto orientation(EntityId id) const -> Quaternion4f {
        auto const type{id.entity_type()};
        return order(type).get(id, orientations(type));
    }
    void set_location(EntityId id, Vector3f location) {
        auto const type{id.entity_type()};
        order(type).set(id, locations(type), location);
    }
    void set_orientation(EntityId id, Quaternion4f orientation) {
        auto const type{id.entity_type()};
        order(type).set(id, orientations(type), orientation);
    }

    void append(EntityType type, std::span<EntityId const> ids) {
        assert(!is_hull(type));
        append_spatial(type, ids);
    }

    void append_hulls(EntityType type,
                      std::span<EntityId const> ids,
                      std::span<Team const> teams,
                      auto const& initial) {
        append_spatial(type, ids);
        storage_.teams.append(type, ids, teams);
        storage_.health.append(type, ids, initial);
    }

    template <typename T>
    auto aligned_value(EntityId id, std::span<T> column) const -> T& {
        return order(id.entity_type()).get(id, column);
    }
    void
        retire(auto& owner, std::span<EntityId const> victims, std::pmr::memory_resource& scratch) {
        if (victims.empty()) {
            return;
        }
        auto const type{victims.front().entity_type()};
        order(type).retire(owner, victims, scratch, [&](std::span<std::uint32_t const> removed) {
            if (is_moving(type)) {
                storage_.motion.block(type).data.remove_at_swap(removed);
            } else {
                storage_.stationary.block(type).data.remove_at_swap(removed);
            }
            if (is_turning(type)) {
                storage_.turning.remove_at_swap(removed);
            }
            if (is_fixed_orientation(type)) {
                storage_.fixed.block(type).remove_at_swap(removed);
            }
        });
    }

    void gather_motion(EntityRuns const& batch,
                       EntityTypeRun run,
                       vectors3f::View locations,
                       vectors3f::View velocities,
                       std::span<std::uint8_t> found) const;
    void scatter_motion(std::span<EntityId const> ids,
                        vectors3f::ConstView locations,
                        vectors3f::ConstView velocities);

    tasks::ExecutorTable executors;
  private:
    void append_spatial(EntityType type, std::span<EntityId const> ids) {
        auto const count{static_cast<std::uint32_t>(ids.size())};
        assert(std::ranges::all_of(ids, [type](EntityId id) { return id.entity_type() == type; }));
        if (is_moving(type)) {
            storage_.motion.block(type).append(ids);
        } else {
            storage_.stationary.block(type).append(ids);
        }
        if (is_turning(type)) {
            storage_.turning.add_defaulted(count);
        }
        if (is_fixed_orientation(type)) {
            storage_.fixed.block(type).add_defaulted(count);
        }
    }

    SimulationTables storage_;
};

struct EntityAccess {
    EntityTables const& tables;
    PlayerSpatialData player{};

    auto contains(EntityId id) const -> bool {
        return id.is_valid() &&
               (id.entity_type() == EntityType::PlayerShip ? id == player.id : tables.contains(id));
    }
    auto team(EntityId id) const -> Team {
        return id.entity_type() == EntityType::PlayerShip ? player.team : tables.team(id);
    }
    auto health(EntityId id) const -> Health {
        return id.entity_type() == EntityType::PlayerShip ? player.health : tables.health(id);
    }
    auto velocity(EntityId id) const -> Vector3f {
        return id.entity_type() == EntityType::PlayerShip ? player.velocity : tables.velocity(id);
    }
    auto orientation(EntityId id) const -> Quaternion4f {
        return id.entity_type() == EntityType::PlayerShip ? player.orientation
                                                          : tables.orientation(id);
    }
    auto location(EntityId id) const -> Vector3f {
        return id.entity_type() == EntityType::PlayerShip ? player.location : tables.location(id);
    }

    void gather_motion(EntityRuns const& batch,
                       vectors3f::View locations,
                       vectors3f::View velocities = {},
                       std::span<std::uint8_t> found = {}) const;
};
}
