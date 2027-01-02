#pragma once

#include <ioj/levels/launch_options.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_position.h>
#include <ioj/string_id.h>

#include <cstdint>
#include <expected>
#include <optional>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif

namespace ioj {
class Strings;

enum class CliCommand : std::uint8_t { Play, Observe, Benchmark, Reset };

struct CliArgs {
    CliCommand command{};

    WindowPosition initial_window_position{};
    std::optional<LaunchDisplayMode> launch_display_mode;
    std::optional<ScreenResolution> initial_window_size;
    bool profiling{};
    StringId level{};
    int game_speed{1};

    // Directories
    StringId user_dir{};
    StringId level_scripts_dir{};

    // Benchmarking
    double simulated_seconds{};

    // Observer
    levels::ObserverCameraPose camera;
};

using CliResult = std::expected<CliArgs, int>;

// Print CLI11 help or diagnostics and return the associated exit status on early exit.
auto parse_cli_args(int argc, char** argv, Strings& strings) noexcept -> CliResult;
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
