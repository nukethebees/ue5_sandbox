#pragma once

#include <ioj/settings/application_settings.h>

#include <algorithm>

namespace ioj {
inline auto initial_observer_speed(ObserverSettings const& settings) -> float {
    return std::clamp(50000.f, settings.speed_step.get(), settings.max_speed.get());
}
}
