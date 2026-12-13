#pragma once

#include <ioj/build_configuration.h>

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <print>
#include <ratio>
#include <string_view>
#include <vector>

namespace ioj {
class StartupTimings {
  public:
    using Clock = std::chrono::steady_clock;

    StartupTimings(Clock::time_point main_entry, bool enabled) {
        if constexpr (!shipping) {
            if (enabled) {
                marks_.push_back({"main entry", main_entry});
            }
        }
    }

    void mark(std::string_view phase) {
        if constexpr (!shipping) {
            if (!marks_.empty()) {
                marks_.push_back({phase, Clock::now()});
            }
        }
    }

    void report() const {
        if constexpr (!shipping) {
            auto const count{marks_.size()};
            for (std::size_t i{1}; i < count; ++i) {
                auto const elapsed{marks_[i].time - marks_[i - 1].time};
                std::println(stderr,
                             "Startup: {:8.2f} ms  {}",
                             std::chrono::duration<double, std::milli>{elapsed}.count(),
                             marks_[i].phase);
            }
        }
    }

  private:
    struct Mark {
        std::string_view phase;
        Clock::time_point time;
    };

    std::vector<Mark> marks_;
};
}
