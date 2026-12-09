#pragma once

#include <ioj/input/logical/flight_bindings.h>
#include <ioj/s7/record_schema.h>

#include <array>
#include <cstddef>
#include <string_view>

namespace ioj::s7 {
template <>
struct RecordSchema<FlightBindings> {
    static constexpr std::string_view tag{"flight-bindings"};
    static constexpr bool writable{true};
    static constexpr auto field_names{[] {
        std::array<std::string_view, enum_count<FlightMapping>()> names{};
        for (auto mapping : EnumTraits<FlightMapping>::values) {
            names[static_cast<std::size_t>(mapping)] = to_serialized_string(mapping);
        }
        return names;
    }()};

    template <std::size_t Index>
    struct field {
        static constexpr decltype(auto) get(auto& value) {
            return value[EnumTraits<FlightMapping>::values[Index]];
        }
    };
};
}
