#pragma once

#include <ioj/input/logical/flight_bindings.h>

#include <initializer_list>

namespace ioj::testing {
struct BindingAssignment {
    FlightMapping mapping;
    PhysicalKey input;
};

inline void set_bindings(FlightBindings& bindings,
                         std::initializer_list<BindingAssignment> assignments) {
    for (auto const assignment : assignments) {
        bindings[assignment.mapping] = assignment.input;
    }
}
}
