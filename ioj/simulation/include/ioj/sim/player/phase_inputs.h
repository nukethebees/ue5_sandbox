#pragma once
#include <ioj/levels/team.h>
#include <ioj/sim/player/player_events.h>

namespace ioj {
class FrameMemoryResource;
}

namespace ioj::sim {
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
    PlayerEvents& events;
    Missiles& missiles;
    Team team;
};

struct ResolutionInputs {
    DamageQueue const& damage_queue;
    EntityDeathInfo& deaths;
};
} // namespace ioj::sim::player
