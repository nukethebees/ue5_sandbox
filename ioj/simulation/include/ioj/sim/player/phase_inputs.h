#pragma once

#include <ioj/sim/player/fire_requests.h>

namespace ioj::sim {
struct EntityTables;
class Missiles;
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
    float pitch;
    float yaw;
    FireRequests fire_requests;
};
} // namespace ioj::sim::player
