#pragma once

#include "ioj/sim/player/flight_response.h"
#include "ioj/sim/player/space_ship_common.h"
namespace ioj::sim::player {
struct FlightControllerState {
    FlightResponse speed_response{};
    FlightResponse brake_response{};
    float roll_angle{0.0f};
    double elapsed_since_spawn{0.0};
    BoostBrakeState effective_action{};
};
} // namespace ioj::sim::player
