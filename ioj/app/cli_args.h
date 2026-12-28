#pragma once

#include "app/application_work.h"
#include "app/run_mode.h"
#include <ioj/levels/launch_options.h>

#include <cstdint>
#include <expected>
#include <filesystem>

namespace ioj {
enum class CliCommand : std::uint8_t { MainMenu, Play, Observe, Reset };
enum class DisplayMode : std::uint8_t { Windowed, WindowedOnTop };

struct CliArgs {
    CliCommand command{CliCommand::MainMenu};
    DisplayMode display_mode{DisplayMode::Windowed};
    std::filesystem::path level;
    levels::ObserverCameraPose camera;
    PlayerResets resets{};
    RunMode run_mode{RunMode::Play};
};

using CliResult = std::expected<CliArgs, int>;

// Print CLI11 help or diagnostics and return the associated exit status on early exit.
auto parse_cli_args(int argc, char** argv) -> CliResult;
}
