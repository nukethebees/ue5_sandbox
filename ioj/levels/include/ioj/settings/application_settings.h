#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <string_view>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
namespace ioj {
struct ObserverSettings {
    bool operator==(ObserverSettings const&) const = default;
    ioj::PositiveFinite<float> max_speed{5e+05f};
    ioj::PositiveFinite<float> speed_step{5000.0f};
};
struct ApplicationSettings {
    bool operator==(ApplicationSettings const&) const = default;
    bool unlock_all_levels{false};
    bool start_levels_paused{false};
    bool print_save_data{false};
    bool frame_log_footer{false};
    ObserverSettings observer{};
};
} // namespace ioj
namespace ioj::s7 {
template <>
struct RecordSchema<ObserverSettings> {
    static constexpr std::string_view tag{"observer"};
    static constexpr std::array<std::string_view, 2> field_names{"max-speed", "speed-step"};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<ApplicationSettings> {
    static constexpr std::string_view tag{"application"};
    static constexpr std::array<std::string_view, 5> field_names{"unlock-all-levels",
                                                                 "start-levels-paused",
                                                                 "print-save-data",
                                                                 "frame-log-footer",
                                                                 "observer"};
};
} // namespace ioj::s7

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
