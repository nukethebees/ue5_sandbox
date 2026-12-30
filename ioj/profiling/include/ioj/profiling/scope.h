#pragma once

#include <cstdint>

#if defined(IOJ_WITH_TRACY)
#include <tracy/Tracy.hpp>

#define IOJ_PROFILE_SCOPE(name) ZoneNamedN(ioj_profile_zone, name, TracyIsStarted)
#else
#define IOJ_PROFILE_SCOPE(name) static_cast<void>(0)
#endif

namespace ioj::profiling {
#if defined(IOJ_WITH_TRACY)
inline constexpr bool available{true};

inline void plot(char const* const name, std::int64_t const value) noexcept {
    if (TracyIsStarted) {
        TracyPlot(name, value);
    }
}

inline void mark_frame(char const* const name) noexcept {
    if (TracyIsStarted) {
        FrameMarkNamed(name);
    }
}
#else
inline constexpr bool available{false};

inline void plot(char const*, std::int64_t) noexcept {}
inline void mark_frame(char const*) noexcept {}
#endif
}
