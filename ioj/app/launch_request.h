#pragma once

#include "player/application_work.h"
#include <ioj/levels/launch_options.h>

namespace ioj {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct LaunchRequest {
    LevelHandle level_handle;
    levels::LaunchOptions options;
    bool direct{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
