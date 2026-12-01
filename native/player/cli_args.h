#pragma once

#include "player/run_mode.h"
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace ioj {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CliArgs {
    std::filesystem::path level_path;
    std::filesystem::path editor_scripts_directory;
    std::filesystem::path user_directory;
    std::filesystem::path startup_trace;
    std::optional<LaunchDisplayMode> launch_display_mode;
    std::optional<ScreenResolution> initial_window_size;
    RunMode run_mode{RunMode::Play};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

using CliResult = std::expected<CliArgs, int>;

// Print CLI11 help or diagnostics and return the associated exit status on early exit.
auto parse_cli_args(int argc, char** argv) -> CliResult;
}
