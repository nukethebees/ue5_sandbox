#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_mode.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/rotator_types.h>
#include <ioj/vector.h>

#include <optional>

namespace ioj::levels {

namespace launch {
inline constexpr double default_time_scale{1.0};
inline constexpr double maximum_time_scale{100.0};

using TimeScale = ConstrainedValue<double,
                                   ConstrainedValuePolicy{
                                       [](double const value) constexpr noexcept -> bool {
                                           return value > 0.0 && value <= maximum_time_scale;
                                       },
                                       "Requested time scale must be finite and in (0, 100]."}>;
}

struct ObserverView {
    Vector3d position;
    Rotator3d rotation;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LaunchOptions {
    LaunchMode launch_mode{LaunchMode::Running};
    launch::TimeScale requested_time_scale{launch::default_time_scale};
    PresentationMode presentation_mode{PresentationMode::Visual};
    std::optional<PositiveFinite<double>> simulated_duration_seconds{};
    ControlContext control_context{ControlContext::Player};
    std::optional<ObserverView> observer_view{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

}
