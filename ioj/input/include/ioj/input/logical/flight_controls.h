#pragma once

#include <ioj/input/logical/flight_mapping.h>
#include <ioj/input/physical/physical_key.h>

namespace ioj {
auto accepts_binding(FlightMapping mapping, PhysicalKey key) -> bool;
}
