#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/health.h>
#include <ioj/sim/infrastructure/entity.h>
#include <ioj/sim/levels/level_entity_ref.h>
#include <ioj/transform3d.h>
#include <ioj/vector_value_math.h>

#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct DamageResolution;
struct EntityDeathInfo;
struct EntityTables;
struct SpawnContext;

struct InfrastructureSpawn {
    LevelEntityRef reference;
    InfrastructureEntity entity;
    Vector3d position;
    Health health;
};

class InfrastructureEntities {
  public:
    InfrastructureEntities(Health missile_health, std::pmr::memory_resource& memory);

    static auto default_health(EntityType type) -> Health;
    auto spawn_missile(Team team, Transform3d const& muzzle, SpawnContext context) -> EntityId;
    auto spawn(EntityType type, InfrastructureSpawn const& spawn, SpawnContext context) -> EntityId;
    void publish(EntityTables& tables) const;
    void resolve(EntityTables& tables,
                 DamageResolution const& damage,
                 std::span<EntityId const> detonated_mines,
                 EntityDeathInfo& deaths);
    void remove_entities(EntityTables& tables);

    auto rows(EntityType type) const -> std::span<InfrastructureEntity const> {
        return groups_[type].rows;
    }
    auto ids(EntityType type) const -> std::span<EntityId const> { return groups_[type].ids; }
    auto teams(EntityType type) const -> std::span<Team const> { return groups_[type].teams; }
  private:
    auto maximum_health(EntityType type) const -> Health;

    struct Group {
        explicit Group(std::pmr::memory_resource& memory)
            : rows{&memory}
            , ids{&memory}
            , teams{&memory}
            , removals{&memory} {}
        std::pmr::vector<InfrastructureEntity> rows;
        std::pmr::vector<EntityId> ids;
        std::pmr::vector<Team> teams;
        std::pmr::vector<std::uint32_t> removals;
    };
    EnumArray<Group, EntityType> groups_;
    Health missile_health_;
};
}
