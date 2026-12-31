#pragma once

#include <cstdint>
#include <limits>

namespace ioj::memory {
struct PageCount {
    using value_type = std::uint32_t;

    value_type value;
};
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-snake-case"
#endif

template <>
struct std::numeric_limits<ioj::memory::PageCount>
    : std::numeric_limits<ioj::memory::PageCount::value_type> {
  private:
    using PageCount = ioj::memory::PageCount;
    using Limits = std::numeric_limits<PageCount::value_type>;

  public:
    static constexpr auto min() noexcept -> PageCount { return PageCount{Limits::min()}; }
    static constexpr auto max() noexcept -> PageCount { return PageCount{Limits::max()}; }
    static constexpr auto lowest() noexcept -> PageCount { return min(); }
    static constexpr auto epsilon() noexcept -> PageCount { return {}; }
    static constexpr auto round_error() noexcept -> PageCount { return {}; }
    static constexpr auto infinity() noexcept -> PageCount { return {}; }
    static constexpr auto quiet_NaN() noexcept -> PageCount { return {}; }
    static constexpr auto signaling_NaN() noexcept -> PageCount { return {}; }
    static constexpr auto denorm_min() noexcept -> PageCount { return {}; }
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
