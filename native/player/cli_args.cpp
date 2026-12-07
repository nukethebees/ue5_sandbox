#include "player/cli_args.h"

#include "player/cli.h"
#include "player/run_mode.h"
#include <ioj/build_configuration.h>
#include <ioj/expected.h>
#include <ioj/game_version.h>
#include <ioj/levels/launch_options.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <CLI/CLI.hpp>
#include <SDL3/SDL_rect.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <expected>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace ioj {
namespace {
auto parse_integer(std::string_view text, std::int32_t& value) -> bool {
    auto const end{text.data() + text.size()};
    auto const result{std::from_chars(text.data(), end, value)};
    return result.ec == std::errc{} && result.ptr == end;
}

auto parse_resolution(std::string_view text) -> std::optional<ioj::ScreenResolution> {
    auto const separator{text.find('x')};
    ioj::ScreenResolution size{};
    if (separator == text.npos || !parse_integer(text.substr(0, separator), size.width) ||
        !parse_integer(text.substr(separator + 1), size.height) || size.width <= 0 ||
        size.height <= 0) {
        return {};
    }

    return size;
}

auto parse_position(std::string_view text) -> std::optional<SDL_Point> {
    auto const coordinate = [](std::string_view component, int& value) {
        if (component.starts_with('+')) {
            component.remove_prefix(1);
            return !component.starts_with('-') && parse_integer(component, value);
        }

        return parse_integer(component, value);
    };

    auto const separator{text.find(',')};
    SDL_Point position{};
    if (separator == text.npos || !coordinate(text.substr(0, separator), position.x) ||
        !coordinate(text.substr(separator + 1), position.y)) {
        return {};
    }

    return position;
}
}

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

    auto set_size = [&](std::string const& text) {
        args.initial_window_size = parse_resolution(text);
        if (!args.initial_window_size) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
            throw CLI::ValidationError("--window-size", "expected positive WIDTHxHEIGHT in pixels");
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        }
    };
    app.add_option_function<std::string>(
           "--window-size", set_size, "Initial client size for windowed mode")
        ->type_name("WIDTHxHEIGHT");

    std::string window_position;
    auto const* position_option{
        app.add_option("--window-position", window_position, "Initial game window desktop position")
            ->type_name("X,Y")};
    app.add_flag_callback(
        "--no-remember-window-position",
        [&] { args.window_position_memory = WindowPositionMemory::Ignore; },
        "Skip loading and saving the game window position");

    auto* const readiness = app.add_flag_callback(
        "--exit-when-ready",
        [&] { args.run_mode = RunMode::ExitWhenReady; },
        "Exit after the menu or level is ready (headless by default)");

    auto* const level{app.add_option(
        "--level", args.level.path, "S7 level (absolute or relative to the staged project)")};
    std::array<double, 6> pose{};
    auto* const view_from{
        app.add_option(
               "--view-from",
               pose,
               "Watch without a player ship from this world position and rotation (degrees)")
            ->type_name("X Y Z PITCH YAW ROLL")
            ->needs(level)};
    app.add_option("--editor-scripts",
                   args.editor_scripts_directory,
                   "Read settings and preferences from this LevelScripts directory")
        ->check(CLI::ExistingDirectory);
    app.add_option("--user-dir",
                   args.user_directory,
                   "Use this directory for Unreal saves and personal preferences");
    double measured_seconds{};
    CLI::Option* duration{};
#if !IOJ_SHIPPING || IOJ_SHIPPING_BENCHMARK
    duration = app.add_option("--seconds",
                              measured_seconds,
                              "Measure gameplay frames for this many simulated seconds and exit")
                   ->needs(level)
                   ->excludes(readiness);
#if defined(IOJ_WITH_TRACY)
    app.add_option("--wait-for-profiler",
                   args.level.profiler_wait_seconds,
                   "Wait for a Tracy connection before starting the timed level")
        ->type_name("SECONDS")
        ->needs(duration)
        ->check(CLI::PositiveNumber);
#endif
#endif
    if constexpr (!shipping) {
        app.add_option("--startup-trace",
                       args.startup_trace,
                       "Write an Unreal Insights startup trace to this .utrace file");
    }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        app.parse(argc, argv);
        if (!std::isfinite(args.level.profiler_wait_seconds)) {
            throw CLI::ValidationError("--wait-for-profiler",
                                       "expected a positive finite duration");
        }
        if (duration && duration->count()) {
            if (!std::isfinite(measured_seconds) || measured_seconds <= 0.) {
                throw CLI::ValidationError("--seconds", "expected a positive finite duration");
            }
            args.level.options.simulated_duration_seconds =
                PositiveFinite<double>::make(measured_seconds);
        }
        if (view_from->count()) {
            if (!std::ranges::all_of(pose, [](double value) { return std::isfinite(value); })) {
                throw CLI::ValidationError("--view-from", "requires six finite coordinates");
            }
            args.level.options.observer_view =
                levels::ObserverView{{pose[0], pose[1], pose[2]}, {pose[3], pose[4], pose[5]}};
        }

        if (position_option->count() != 0) {
            args.initial_window_position = parse_position(window_position);
            if (!args.initial_window_position) {
                throw CLI::ValidationError("--window-position",
                                           "expected signed X,Y desktop coordinates");
            }
        }

        if (args.initial_window_size && args.launch_display_mode != LaunchDisplayMode::Windowed) {
            throw CLI::ValidationError("--window-size", "requires --display-mode windowed");
        }
    } catch (CLI::ParseError const& error) {
        if (error.get_exit_code() == 0) {
            prepare_cli_stdout();
        }

        auto const exit_code{app.exit(error)};
        std::cout.flush();
        return ioj::err<CliResult>(exit_code);
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    return args;
}
}
