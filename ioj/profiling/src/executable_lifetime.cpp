#include <ioj/profiling/executable_lifetime.h>

#if defined(IOJ_WITH_TRACY)
#include <tracy/Tracy.hpp>
#endif

namespace ioj::profiling {
#if defined(IOJ_WITH_TRACY)
ExecutableLifetime::ExecutableLifetime(bool requested) {
    if (requested) {
        tracy::StartupProfiler();
    }
}

ExecutableLifetime::~ExecutableLifetime() {
    if (TracyIsStarted) {
        tracy::ShutdownProfiler();
    }
}
#else
ExecutableLifetime::ExecutableLifetime(bool) {}
ExecutableLifetime::~ExecutableLifetime() = default;
#endif
}
