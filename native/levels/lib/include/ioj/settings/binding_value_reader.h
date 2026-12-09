#pragma once

#include <ioj/input/logical/flight_controls.h>
#include <ioj/s7/record_reader.h>
#include <ioj/settings/binding_value_schema.h>

namespace ioj::s7 {
template <>
struct TypeReader<FlightBindings> : RecordReader<FlightBindings> {
    static void decode(DecodeContext context, FlightBindings& bindings) {
        RecordReader<FlightBindings>::decode(context, bindings);
        for (auto mapping : EnumTraits<FlightMapping>::values) {
            auto const key{bindings[mapping]};
            if (key != PhysicalKey::Unbound && !accepts_binding(mapping, key)) {
                context.errors.push_back({AstErrorCode::InvalidType,
                                          field_path(context.path, to_serialized_string(mapping)),
                                          "Incompatible input device"});
            }
        }
    }
};
}
