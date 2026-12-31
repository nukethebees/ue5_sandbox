#pragma once

#include "app/application_command.h"
#include <ioj/levels/launch_options.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_position.h>

#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif

namespace ioj {
enum class CliCommand : std::uint8_t { MainMenu, Play, Observe, Benchmark, Reset };

struct BenchmarkArgs {
    std::string_view level_path{};
    double simulated_seconds{};
    int game_speed{1};
};

struct PlayArgs {
    std::string_view level{};
};

struct ObserveArgs {
    std::string_view level{};
    levels::ObserverCameraPose camera;
};


struct CliArgs {
    CliCommand command{CliCommand::MainMenu};
    PlayArgs play;
    ObserveArgs observe;
    BenchmarkArgs benchmark;
    WindowPosition initial_window_position{};
    std::string_view user_directory{};
    std::optional<LaunchDisplayMode> launch_display_mode;
    std::optional<ScreenResolution> initial_window_size;
    PlayerResets resets{};
    bool profiling{};

};


using CliResult = std::expected<CliArgs, int>;

// Print CLI11 help or diagnostics and return the associated exit status on early exit.
auto parse_cli_args(int argc, char** argv) noexcept -> CliResult;
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
