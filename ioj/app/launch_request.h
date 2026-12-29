#pragma once

#include "app/application_command.h"
#include <ioj/duration.h>
#include <ioj/levels/launch_options.h>

namespace ioj {
struct LaunchRequest {
    LevelHandle level_handle;
    levels::LaunchOptions options;
    Duration duration{};
};
}
