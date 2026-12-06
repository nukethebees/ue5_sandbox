#pragma once
#include <ioj/sim/player/player_events.h>

namespace ioj::sim {
struct DamageResolution;
class HealthTable;
struct EntityDeathInfo;
}

namespace ioj::sim::lasers {
struct Sim;
}

namespace ioj::sim::player {
struct ActionInputs {
    float dt{};
    lasers::Sim& laser_simulation;
    PlayerEvents& events;
};

struct ResolutionInputs {
    HealthTable& health_table;
    DamageResolution const& damage;
    EntityDeathInfo& deaths;
};
} // namespace ioj::sim::player
