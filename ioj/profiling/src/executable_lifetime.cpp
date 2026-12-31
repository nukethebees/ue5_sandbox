#include <ioj/profiling/executable_lifetime.h>

#if defined(IOJ_WITH_TRACY)
#include <tracy/Tracy.hpp>
#endif

namespace ioj::profiling {
#if defined(IOJ_WITH_TRACY)
ExecutableLifetime::ExecutableLifetime(bool requested) noexcept {
    if (requested) {
        tracy::StartupProfiler();
    }
}

ExecutableLifetime::~ExecutableLifetime() noexcept {
    if (TracyIsStarted) {
        tracy::ShutdownProfiler();
    }
}
#else
ExecutableLifetime::ExecutableLifetime(bool) noexcept {}
ExecutableLifetime::~ExecutableLifetime() noexcept = default;
#endif
}
