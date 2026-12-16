#include "app/cli_args.h"

#include "app/cli.h"
#include "app/run_mode.h"
#include <ioj/build_configuration.h>
#include <ioj/expected.h>
#include <ioj/game_version.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_position.h>
#include <ioj/vector.h>

#include <sandbox/simulation_benchmark/command_line.hpp>

#include <CLI/CLI.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
template <typename T>
auto parse_number(std::string_view text, T& value) -> bool {
    auto const end{text.data() + text.size()};
    auto const result{std::from_chars(text.data(), end, value)};
    return result.ec == std::errc{} && result.ptr == end;
}

auto parse_resolution(std::string_view text) -> std::optional<ioj::ScreenResolution> {
    auto const separator{text.find('x')};
    ioj::ScreenResolution size{};
    if (separator == text.npos || !parse_number(text.substr(0, separator), size.width) ||
        !parse_number(text.substr(separator + 1), size.height) || size.width <= 0 ||
        size.height <= 0) {
        return {};
    }

    return size;
}

auto validate_camera_component(std::string_view text) -> std::string {
    if (text.starts_with('+') && !text.starts_with("+-")) {
        text.remove_prefix(1);
    }

    float value{};
    if (!parse_number(text, value) || !std::isfinite(value)) {
        return "expected a finite decimal number";
    }

    return {};
}

auto normalize_window_coordinate(std::string& text) -> std::string {
    int value{};
    if (!parse_number(text, value)) {
        return "expected a decimal integer";
    }

    text = std::to_string(value);
    return {};
}

template <typename T, std::size_t N>
auto add_option(CLI::App& app, std::string name, Vector<T, N>& value, std::string description)
    -> CLI::Option* {
    return app.add_option<Vector<T, N>, std::array<T, N>>(
        std::move(name), value, std::move(description));
}
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
// Parse UTF-8 arguments before starting the engine.
auto parse_cli_args(int argc, char** argv) -> CliResult {
    CLI::App app{"Isle of Jebbers"};
    argv = app.ensure_utf8(argv);
    app.set_version_flag("--version", std::string{game_version()});

    CliArgs args{};
    app.add_option(
           "--display-mode",
           [&](CLI::results_t const& values) {
               args.launch_display_mode = try_parse_serialized_launch_display_mode(values.front());
               return args.launch_display_mode.has_value();
           },
           "Select the initial display mode")
        ->type_name("{headless,windowed,borderless}");

    app.add_option(
           "--window-size",
           [&](CLI::results_t const& values) {
               args.initial_window_size = parse_resolution(values.front());
               return args.initial_window_size.has_value();
           },
           "Initial client size for windowed mode")
        ->type_name("WIDTHxHEIGHT");

    auto const* window_position{app.add_option<WindowPosition, std::array<int, 2>>(
                                       "--window-position",
                                       args.initial_window_position,
                                       "Initial window position in desktop coordinates")
                                    ->transform(CLI::Validator{normalize_window_coordinate, ""})
                                    ->type_name("X Y")};

    app.add_flag_callback(
        "--exit-when-ready",
        [&] { args.run_mode = RunMode::ExitWhenReady; },
        "Exit after the level is ready (headless by default)");

    app.require_subcommand(0, 1);
    auto* const reset{app.add_subcommand("reset", "Delete selected player data and exit")
                          ->fallthrough()
                          ->require_subcommand(1, 2)};
    reset->add_subcommand("preferences", "Delete personal preferences")->callback([&] {
        args.resets.set(PlayerReset::Preferences);
    });
    reset->add_subcommand("profiles", "Delete saved profiles, backups, and profile selection")
        ->callback([&] { args.resets.set(PlayerReset::Profiles); });
    reset->callback([&] { args.command = CliCommand::Reset; });

    auto* const benchmark{simulation_benchmark::add_benchmark_command(app, args.benchmark)};
    benchmark->callback([&] { args.command = CliCommand::Benchmark; });
    auto* const play{
        app.add_subcommand("play", "Play a level from its authored viewpoint")->fallthrough()};
    play->add_option("level", args.play.level, "S7 level path")->required();
    play->callback([&] { args.command = CliCommand::Play; });

    auto* const observe{
        app.add_subcommand("observe", "Watch a level in the battle viewer")->fallthrough()};
    observe->add_option("level", args.observe.level, "S7 level path")->required();
    Vector3f orientation{};
    add_option(*observe,
               "--position",
               args.observe.camera.position,
               "Initial world position (default 0 0 0)")
        ->check(validate_camera_component)
        ->type_name("X Y Z");
    add_option(
        *observe, "--orientation", orientation, "Initial rotation in degrees (default 0 0 0)")
        ->check(validate_camera_component)
        ->type_name("PITCH YAW ROLL");
    observe->callback([&] {
        args.command = CliCommand::Observe;
        args.observe.camera.orientation = {orientation.x(), orientation.y(), orientation.z()};
    });

    app.add_option("--editor-scripts",
                   args.editor_scripts_directory,
                   "Read settings and preferences from this LevelScripts directory")
        ->check(CLI::ExistingDirectory);
    app.add_option("--user-dir",
                   args.user_directory,
                   "Use this directory for Unreal saves and personal preferences");
    if constexpr (!shipping) {
        app.add_option("--startup-trace",
                       args.startup_trace,
                       "Write an Unreal Insights startup trace to this .utrace file");
    }

    try {
        app.parse(argc, argv);
        if (args.command == CliCommand::MainMenu) {
            if (args.launch_display_mode == LaunchDisplayMode::Headless) {
                throw CLI::ValidationError("--display-mode",
                                           "the main menu requires a visible window");
            }
            if (args.run_mode == RunMode::ExitWhenReady) {
                throw CLI::ValidationError("--exit-when-ready", "requires play or observe");
            }
        }
        if (window_position->count() && args.launch_display_mode &&
            *args.launch_display_mode != LaunchDisplayMode::Windowed) {
            throw CLI::ValidationError("--window-position", "requires a windowed display");
        }
        if (args.command == CliCommand::Benchmark) {
            if (auto error{
                    simulation_benchmark::validate_benchmark_options(args.benchmark, *benchmark)};
                !error.empty()) {
                throw CLI::ValidationError("benchmark", error);
            }
            if (args.run_mode == RunMode::ExitWhenReady) {
                throw CLI::ValidationError("--exit-when-ready",
                                           "cannot be combined with benchmark");
            }
            args.run_mode = RunMode::Benchmark;
        }
        if (args.initial_window_size && args.launch_display_mode != LaunchDisplayMode::Windowed) {
            throw CLI::ValidationError("--window-size", "requires --display-mode windowed");
        }
    } catch (CLI::ParseError const& error) {
        prepare_cli_stdout();

        auto const exit_code{app.exit(error)};
        std::fflush(stdout);
        return ioj::err<CliResult>(exit_code);
    }

    return args;
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
