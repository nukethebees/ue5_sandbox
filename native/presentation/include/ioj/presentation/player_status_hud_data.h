#pragma once
#include <ioj/sim/entities/ship_health.h>

namespace ioj::presentation {
struct PlayerStatusHudData {
    auto operator==(PlayerStatusHudData const&) const -> bool = default;

    sim::ShipHealth health{};
};
}
