#pragma once
#include <ioj/sim/entities/entity_id.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim {
struct EntityTables;
class DamageQueue;
class Missiles;
struct EntityDeathInfo;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::player {
struct ActionInputs {
    lasers::Sim& laser_simulation;
    Missiles& missiles;
    EntityTables& tables;
    float dt;
};

struct ResolutionInputs {
    DamageQueue const& damage_queue;
    std::pmr::vector<EntityId>& removals;
    EntityDeathInfo& deaths;
};
} // namespace ioj::sim::player
