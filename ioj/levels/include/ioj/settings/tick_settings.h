#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/frequency.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <string_view>
namespace ioj::settings {
struct TickSettings {
    static constexpr std::array<std::string_view, 2> member_names{"tick_rate", "time_scale"};
    bool operator==(TickSettings const&) const = default;
    Frequency tick_rate{60.0};
    ioj::PositiveFinite<double> time_scale{1.0};
};
} // namespace ioj::settings
namespace ioj::s7 {
template <>
struct RecordSchema<settings::TickSettings> {
    static constexpr std::string_view tag{"tick"};
    static constexpr std::array<std::string_view, 2> field_names{"tick-rate", "time-scale"};
};
} // namespace ioj::s7
