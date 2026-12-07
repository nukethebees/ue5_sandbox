#pragma once

#include "player/run_mode.h"
#include <ioj/levels/launch_options.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <SDL3/SDL_rect.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace ioj {
enum class WindowPositionMemory : std::uint8_t { Remember, Ignore };

struct DirectLevelLaunch {
    std::filesystem::path path;
    levels::LaunchOptions options;
    double profiler_wait_seconds{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CliArgs {
    DirectLevelLaunch level;
    std::filesystem::path editor_scripts_directory;
    std::filesystem::path user_directory;
    std::filesystem::path startup_trace;
    std::optional<LaunchDisplayMode> launch_display_mode;
    std::optional<ScreenResolution> initial_window_size;
    std::optional<SDL_Point> initial_window_position;
    WindowPositionMemory window_position_memory{WindowPositionMemory::Remember};
    RunMode run_mode{RunMode::Play};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

using CliResult = std::expected<CliArgs, int>;

// Print CLI11 help or diagnostics and return the associated exit status on early exit.
auto parse_cli_args(int argc, char** argv) -> CliResult;
}
