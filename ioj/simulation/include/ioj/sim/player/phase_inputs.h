#pragma once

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
};
} // namespace ioj::sim::player
