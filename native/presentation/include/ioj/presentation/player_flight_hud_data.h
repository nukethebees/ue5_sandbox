#pragma once

#include <ioj/sim/player/space_ship_common.h>
#include <ioj/vector.h>

namespace ioj::presentation {
struct PlayerFlightHudData {
    auto operator==(PlayerFlightHudData const&) const -> bool = default;

    Vector3d ship_velocity{};
    sim::player::BoostBrakeState boost_brake_state{};
    Vector3d crosshair_origin{};
    Vector3d crosshair_direction{};
};
}
