#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/countdown.h"

#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <vector>

namespace ioj {
template <std::signed_integral Counter>
class PeriodicTickCountdownView {
  public:
    using counter_type = std::remove_const_t<Counter>;

    PeriodicTickCountdownView() = default;
    PeriodicTickCountdownView(std::span<Counter> const remaining_ticks,
                              std::span<counter_type const> const periods) noexcept
        : remaining_ticks_{remaining_ticks}
        , periods_{periods} {
        assert(remaining_ticks_.size() == periods_.size());
    }

    [[nodiscard]] auto num() const noexcept -> std::size_t { return remaining_ticks_.size(); }

    [[nodiscard]] auto operator[](std::size_t const index) const noexcept -> counter_type {
        assert(index < num());
        return remaining_ticks_[index];
    }

    [[nodiscard]] auto is_ready(std::size_t const index) const noexcept -> bool {
        return (*this)[index] <= 0;
    }

    [[nodiscard]] auto try_consume(std::size_t const index) const noexcept -> bool
        requires (!std::is_const_v<Counter>)
    {
        if (!is_ready(index)) {
            return false;
        }

        remaining_ticks_[index] = periods_[index];
        return true;
    }
  private:
    std::span<Counter> remaining_ticks_;
    std::span<counter_type const> periods_;
};

class PeriodicTickCountdown8 {
  public:
    using counter_type = std::int8_t;
    using period_type = Positive<counter_type>;

    [[nodiscard]] auto num() const noexcept -> std::size_t { return periods_.size(); }

    void tick(counter_type const num_ticks) noexcept {
        assert(num_ticks >= 0);
        tick_periodic_countdowns<counter_type>(remaining_ticks_, num_ticks);
    }

    [[nodiscard]] auto try_consume(std::size_t const index) noexcept -> bool {
        return PeriodicTickCountdownView<counter_type>{remaining_ticks_, periods_}.try_consume(
            index);
    }

    void reset() {
        remaining_ticks_.clear();
        periods_.clear();
    }

    void add_started(period_type const period) {
        remaining_ticks_.push_back(period);
        periods_.push_back(period);
    }

  private:
    std::vector<counter_type> remaining_ticks_;
    std::vector<counter_type> periods_;
};
}
