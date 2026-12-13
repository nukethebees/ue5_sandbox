#pragma once

#include <ioj/sim/entities/health.h>

namespace ioj::sim {
struct ShipHealth {
    static constexpr Health default_max_health{100};

    ShipHealth() = default;
    ShipHealth(Health const health_value, Health const maximum)
        : health{health_value}
        , max_health{maximum} {}
    explicit ShipHealth(Health const maximum)
        : health{maximum}
        , max_health{maximum} {}

    auto operator==(ShipHealth const&) const noexcept -> bool = default;
    auto is_alive() const noexcept -> bool { return sim::is_alive(health); }

    Health health{default_max_health};
    Health max_health{default_max_health};
};
} // namespace ioj::sim
