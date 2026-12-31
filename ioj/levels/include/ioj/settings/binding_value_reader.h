#pragma once

#include <ioj/input/logical/flight_bindings.h>
#include <ioj/input/logical/flight_controls.h>
#include <ioj/require.h>
#include <ioj/s7/record_reader.h>

namespace ioj::s7 {
template <>
struct TypeReader<FlightBindings> : RecordReader<FlightBindings> {
    static void decode(DecodeContext context, FlightBindings& bindings) {
        RecordReader<FlightBindings>::decode(context, bindings);
        for (auto mapping : EnumTraits<FlightMapping>::values) {
            auto const key{bindings[mapping]};
            require(key == PhysicalKey::Unbound || accepts_binding(mapping, key),
                    "Incompatible input device");
        }
    }
};
}
