#pragma once

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/lasers/laser_instances.h>
#include <ioj/sim/lasers/laser_spawn_requests.h>

namespace ioj::sim::tests {
inline void add_laser_spawn(lasers::LaserSpawnRequests& requests,
                            Vector3f const location,
                            Rotator3f const rotation,
                            Vector3f const velocity,
                            std::int32_t const damage,
                            float const speed,
                            float const distance,
                            EntityId const instigator,
                            LaserSource const source) {
    auto const row{requests.num()};
    requests.add_uninitialised(1);
    auto const view{requests.view()};
    set_vector(view.locations(), row, location);
    view.rotations().resolve().set(row, to_quaternion(rotation));
    set_vector(view.base_velocities(), row, velocity);
    view.damages()[row] = damage;
    view.speeds()[row] = speed;
    view.max_distances()[row] = distance;
    view.instigator_ids()[row] = instigator;
    view.sources()[row] = source;
}
}
