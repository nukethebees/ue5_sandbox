#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ioj::sim {
struct VolleySchedule {
    auto offset(std::uint32_t volley) const -> double { return first + interval * volley; }

    double first{};
    double interval{};
    std::uint32_t count{};
};

// Schedule the half-open interval [0, dt). The remainder is relative to the next tick.
inline auto schedule_volleys(double& remaining,
                             float dt,
                             float interval,
                             std::uint32_t limit = std::numeric_limits<std::uint32_t>::max())
    -> VolleySchedule {
    auto const first{remaining};
    remaining = std::max(0.0, first - dt);
    if (limit == 0 || first >= dt) {
        return {};
    }
    if (interval == 0.f) {
        return {first, 0.0, 1};
    }

    auto const due{std::ceil((dt - first) / interval)};
    auto const count{static_cast<std::uint32_t>(std::min(due, static_cast<double>(limit)))};
    VolleySchedule const schedule{first, interval, count};
    remaining = std::max(0.0, schedule.offset(count) - dt);
    return schedule;
}
}
