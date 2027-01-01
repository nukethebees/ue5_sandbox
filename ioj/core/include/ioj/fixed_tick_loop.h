#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/frequency.h>

namespace ioj {
struct FixedTickLoop {
    void initialise() noexcept { accumulator = 0.0; }

    [[nodiscard]] auto get_tick_period() const noexcept -> double {
        // Convert the tick rate to seconds per tick.
        return 1.0 / tick_rate.hz();
    }

    void add_time(double const dt) noexcept {
        // Accumulate scaled elapsed time.
        accumulator += dt * time_scale;
    }

    auto try_tick() noexcept -> bool {
        // Consume one full tick when enough time has elapsed.
        auto const period{get_tick_period()};
        if (accumulator < period) {
            return false;
        }

        accumulator -= period;
        return true;
    }

    Frequency tick_rate{60.0};
    PositiveFinite<double> time_scale{1.0};
    double accumulator{};
};
}
