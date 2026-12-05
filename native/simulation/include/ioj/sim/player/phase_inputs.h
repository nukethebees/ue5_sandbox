#pragma once
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/player/player_events.h>
#include <ioj/transform3d.h>

#include <cstdint>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
class DamageQueue;
class HealthTable;
struct EntityDeathInfo;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::player {
struct BombCommand {
    std::uint32_t presses{};
    EntityId source;
    Transform3d muzzle;
    Vector3f inherited_velocity;
};

struct ActionInputs {
    float dt{};
    lasers::Sim& laser_simulation;
    PlayerEvents& events;
    BombCommand& bomb_command;
};

struct ResolutionInputs {
    HealthTable& health_table;
    DamageQueue const& damage_queue;
    EntityDeathInfo& deaths;
};
} // namespace ioj::sim::player
