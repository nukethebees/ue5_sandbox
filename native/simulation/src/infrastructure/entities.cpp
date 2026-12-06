#include "ioj/sim/infrastructure/entities.h"

#include <ioj/diagnostics.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/spawn_context.h>

#include <cassert>

namespace ioj::sim {
InfrastructureEntities::InfrastructureEntities(Health missile_health,
                                               std::pmr::memory_resource& memory)
    : groups_{make_enum_array<EntityType>([&memory] { return Group{memory}; })}
    , missile_health_{missile_health} {}

auto InfrastructureEntities::default_health(EntityType const type) -> Health {
    switch (type) {
        case EntityType::Mine:
        case EntityType::ResourceDeposit:
            return Health{};
        case EntityType::Asteroid:
            return Health{1};
        case EntityType::Transport:
            return Health{100};
        case EntityType::MissilePlatform:
        case EntityType::PowerNode:
        case EntityType::PointsFactory:
        case EntityType::ResourceBuilding:
            return Health{500};
        default:
            fatal_error("Unsupported infrastructure entity type");
    }
}

auto InfrastructureEntities::spawn_missile(Team team,
                                           Transform3d const& muzzle,
                                           SpawnContext context) -> EntityId {
    InfrastructureSpawn missile{};
    missile.entity.team = team;
    missile.entity.rotation = Rotator3f{muzzle.rotator()};
    missile.position = muzzle.location;
    missile.health = missile_health_;
    return spawn(EntityType::Missile, missile, context);
}

auto InfrastructureEntities::spawn(EntityType const type,
                                   InfrastructureSpawn const& spawn,
                                   SpawnContext const context) -> EntityId {
    assert(is_infrastructure(type));
    auto entity{spawn.entity};
    auto& group{groups_[type]};
    if (is_unowned(type)) {
        context.ledger.record_unowned_spawns(type, {&entity.id, 1});
    } else {
        context.ledger.record_spawns(type, entity.team, spawn.health, {&entity.id, 1});
        group.teams.push_back(entity.team);
    }

    auto const id{entity.id};
    group.ids.push_back(id);
    group.rows.push_back(entity);
    context.tables.locations.initialise(id, spawn.position);
    context.tables.orientations.initialise(id, Quaternion4d{to_quaternion(entity.rotation)});
    if (VelocityTable::is_supported_type(type)) {
        context.tables.velocities.initialise(id);
    }
    if (is_damageable(type)) {
        context.tables.health.set_health(id, spawn.health);
    }
    return id;
}

void InfrastructureEntities::publish(EntityTables& tables) const {
    for (auto const type : entity_type_infrastructure_values) {
        auto const& group{groups_[type]};
        auto& lookup{tables.lookups.for_type(type)};
        if (is_damageable(type)) {
            lookup.publish_rows(
                group.ids, group.teams, tables.health.const_view(type), maximum_health(type));
        } else {
            lookup.publish_rows(group.ids, group.teams);
        }
        tables.gather_motion(type, group.ids);
    }
}

auto InfrastructureEntities::maximum_health(EntityType type) const -> Health {
    return type == EntityType::Missile ? missile_health_ : default_health(type);
}

void InfrastructureEntities::resolve(EntityTables& tables,
                                     DamageResolution const& damage,
                                     std::span<EntityId const> const detonated_mines,
                                     EntityDeathInfo& deaths) {
    for (auto const type : entity_type_infrastructure_values) {
        if (is_damageable(type)) {
            resolve_damage_events(damage,
                                  type,
                                  maximum_health(type),
                                  tables.lookups.for_type(type),
                                  tables.locations.rows(type),
                                  tables.health.view(type),
                                  groups_[type].removals,
                                  deaths);
        }
    }

    auto const handles{tables.lookups.for_type(EntityType::Mine).entries()};
    auto const positions{tables.locations.const_view<EntityType::Mine>()};
    for (auto const id : detonated_mines) {
        groups_[EntityType::Mine].removals.push_back(handles[id.index()].index());
        deaths.add(DeathReason::Unknown, id, EntityId{}, Vector3f{positions[id]});
    }
}

void InfrastructureEntities::remove_entities(EntityTables& tables) {
    for (auto const type : entity_type_infrastructure_values) {
        auto& group{groups_[type]};
        if (group.removals.empty()) {
            continue;
        }

        sort_removal_indices(group.removals);
        tables.lookups.for_type(type).retire_rows(group.ids, group.removals);
        for (auto const index : group.removals) {
            group.rows[index] = group.rows.back();
            group.rows.pop_back();
            group.ids[index] = group.ids.back();
            group.ids.pop_back();
            if (!group.teams.empty()) {
                group.teams[index] = group.teams.back();
                group.teams.pop_back();
            }
        }
        group.removals.clear();
        tables.gather_motion(type, group.ids);
    }
}
}
