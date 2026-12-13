#pragma once

#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_type_runs.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/simulation_tables.h>
#include <ioj/sim/player/player_spatial_data.h>
#include <ioj/sim/tasks/executor_table.h>
#include <ioj/vectors3f.h>

#include <algorithm>

namespace ioj::sim {
namespace live_capacity {
inline constexpr auto fighters{entity_lifetime_capacities[EntityType::Fighter]};
inline constexpr auto missiles{entity_lifetime_capacities[EntityType::Missile]};
inline constexpr auto mines{entity_lifetime_capacities[EntityType::Mine]};
inline constexpr auto capitals{entity_lifetime_capacities[EntityType::CapitalShip]};
inline constexpr auto turrets{entity_lifetime_capacities[EntityType::Turret]};
static_assert(FighterRow::is_valid_index(fighters - 1));
static_assert(MissileRow::is_valid_index(missiles - 1));
static_assert(MineRow::is_valid_index(mines - 1));
static_assert(CapitalRow::is_valid_index(capitals - 1));
static_assert(TurretRow::is_valid_index(turrets - 1));
static_assert(MotionRow::is_valid_index(fighters + missiles - 1));
static_assert(StationaryRow::is_valid_index(capitals + turrets + mines - 1));
static_assert(TurningRow::is_valid_index(fighters - 1));
static_assert(FixedRow::is_valid_index(capitals + turrets + missiles - 1));
}
// Own shared entity state indexed by stable identity.
struct EntityTables {
    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : shared{memory}
        , executors{memory} {}

    auto health_rows(EntityType type) const -> std::span<HealthRow const> {
        switch (type) {
            case EntityType::Fighter:
                return shared.fighter_lookup.const_view().health();
            case EntityType::CapitalShip:
                return shared.capital_ship_lookup.const_view().health();
            case EntityType::Turret:
                return shared.turret_lookup.const_view().health();
            default:
                std::unreachable();
        }
    }
    auto health_view(EntityType type) -> HealthView {
        return {type, health_rows(type), shared.health.view(type).healths()};
    }
    auto health_view(EntityType type) const -> HealthConstView {
        return {type, health_rows(type), shared.health.const_view(type).healths()};
    }
    auto health(EntityId id) const -> Health { return health_view(id.entity_type()).health(id); }
    auto teams(EntityType type) const -> std::span<Team const> {
        return shared.teams.const_view(type).teams();
    }

    void with_rows(EntityType type, auto visit) const {
        switch (type) {
            case EntityType::Fighter:
                return visit(shared.fighter_lookup.const_view().fighters());
            case EntityType::CapitalShip:
                return visit(shared.capital_ship_lookup.const_view().capitals());
            case EntityType::Turret:
                return visit(shared.turret_lookup.const_view().turrets());
            case EntityType::Mine:
                return visit(shared.mine_lookup.const_view().mines());
            case EntityType::Missile:
                return visit(shared.missile_lookup.const_view().missiles());
            default:
                std::unreachable();
        }
    }

    auto contains(EntityId id) const -> bool {
        assert(id.is_valid());
        bool live{};
        with_rows(id.entity_type(), [&](auto rows) {
            live = id.index() < rows.size() && rows[id.index()].is_valid();
        });
        return live;
    }

    auto fighter_locations(std::span<EntityId const> ids, Vectors3f& scratch) const
        -> vectors3f::ConstView {
        auto const motion{shared.motion.const_view()};
        auto const positions{motion.view_locations().resolve()};
        auto const count{static_cast<std::uint32_t>(ids.size())};
        if (std::ranges::equal(motion.entity_ids().first(count), ids)) {
            return positions.slice(0, count);
        }

        scratch.reset();
        scratch.add_uninitialised(count);
        auto const output{scratch.view().resolve()};
        auto const rows{shared.fighter_lookup.const_view().motion()};
        for (std::uint32_t i{}; i < count; ++i) {
            output.set(i, positions[rows[ids[i].index()].index()]);
        }
        return output.const_view();
    }

    auto location(EntityId id) const -> Vector3f {
        auto const index{id.index()};
        auto const moving{[&](auto rows) {
            return shared.motion.const_view().view_locations().resolve()[rows[index].index()];
        }};
        auto const fixed{[&](auto rows) {
            return shared.stationary.const_view().view_locations().resolve()[rows[index].index()];
        }};
        switch (id.entity_type()) {
            case EntityType::Fighter:
                return moving(shared.fighter_lookup.const_view().motion());
            case EntityType::Missile:
                return moving(shared.missile_lookup.const_view().motion());
            case EntityType::Mine:
                return fixed(shared.mine_lookup.const_view().stationary());
            case EntityType::CapitalShip:
                return fixed(shared.capital_ship_lookup.const_view().stationary());
            case EntityType::Turret:
                return fixed(shared.turret_lookup.const_view().stationary());
            default:
                std::unreachable();
        }
    }

    static void
        initialise_health(std::span<Health> healths, std::span<Health const> initial, auto rows) {
        assert(initial.size() == healths.size());
        std::ranges::copy(initial, healths.begin());
        auto const added{rows.last(healths.size())};
        auto const count{initial.size()};
        for (std::size_t i{}; i < count; ++i) {
            if (is_dead(initial[i])) {
                added[i] = {};
            }
        }
    }

    SimulationTables shared;
    tasks::ExecutorTable executors;
};

struct EntityAccess {
    EntityTables const& tables;
    PlayerSpatialData player{};

    auto contains(EntityId id) const -> bool {
        return id.entity_type() == EntityType::PlayerShip ? id == player.id : tables.contains(id);
    }
    auto team(EntityId id) const -> Team {
        return id.entity_type() == EntityType::PlayerShip
                 ? player.team
                 : tables.teams(id.entity_type())[id.index()];
    }
    void gather_motion(EntityRuns const& batch,
                       vectors3f::View locations,
                       vectors3f::View velocities = {},
                       std::span<std::uint8_t> found = {}) const;
};
}
