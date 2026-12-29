#pragma once

#include "app/application_command.h"
#include "app/run_mode.h"
#include <ioj/levels/launch_options.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_position.h>

#include <sandbox/simulation_benchmark/command_line.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace ioj {
enum class CliCommand : std::uint8_t { MainMenu, Play, Observe, Benchmark, Reset };

struct PlayArgs {
    std::filesystem::path level;
};

struct ObserveArgs {
    std::filesystem::path level;
    levels::ObserverCameraPose camera;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CliArgs {
    CliCommand command{CliCommand::MainMenu};
    PlayArgs play;
    ObserveArgs observe;
    simulation_benchmark::BenchmarkOptions benchmark;
    WindowPosition initial_window_position{};
    std::filesystem::path user_directory;
    std::filesystem::path startup_trace;
    std::optional<LaunchDisplayMode> launch_display_mode;
    std::optional<ScreenResolution> initial_window_size;
    PlayerResets resets{};
    RunMode run_mode{RunMode::Play};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool profiling{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

using CliResult = std::expected<CliArgs, int>;

// Print CLI11 help or diagnostics and return the associated exit status on early exit.
auto parse_cli_args(int argc, char** argv) -> CliResult;
}
