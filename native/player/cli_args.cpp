#include "player/cli_args.h"

#include "player/cli.h"
#include "player/run_mode.h"
#include <ioj/build_configuration.h>
#include <ioj/expected.h>
#include <ioj/game_version.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <sandbox/simulation_benchmark/command_line.hpp>

#include <CLI/CLI.hpp>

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
auto dimension(std::string_view text, std::int32_t& value) -> bool {
    auto const end{text.data() + text.size()};
    auto const result{std::from_chars(text.data(), end, value)};
    return result.ec == std::errc{} && result.ptr == end && value > 0;
}

auto parse_resolution(std::string_view text) -> std::optional<ioj::ScreenResolution> {
    auto const separator{text.find('x')};
    ioj::ScreenResolution size{};
    if (separator == text.npos || !dimension(text.substr(0, separator), size.width) ||
        !dimension(text.substr(separator + 1), size.height)) {
        return {};
    }

    return size;
}

auto finite_component(std::string_view text, float& value) -> bool {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
        if (text.starts_with('-')) {
            return false;
        }
    }

    auto const end{text.data() + text.size()};
    auto const result{std::from_chars(text.data(), end, value)};
    return result.ec == std::errc{} && result.ptr == end && std::isfinite(value);
}

template <class T>
auto parse_components(CLI::results_t const& values, T& output) -> bool {
    float x{};
    float y{};
    float z{};
    if (values.size() != 3 || !finite_component(values[0], x) || !finite_component(values[1], y) ||
        !finite_component(values[2], z)) {
        return false;
    }

    output = T{x, y, z};
    return true;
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

    auto const* window_position{
        app.add_option(
               "--window-position",
               [&](CLI::results_t const& values) {
                   if (values.size() != 2) {
                       return false;
                   }
                   auto coordinate = [](std::string const& text, std::int32_t& result) {
                       auto const end{text.data() + text.size()};
                       auto const parsed{std::from_chars(text.data(), end, result)};
                       return parsed.ec == std::errc{} && parsed.ptr == end;
                   };
                   return coordinate(values[0], args.initial_window_position.x) &&
                          coordinate(values[1], args.initial_window_position.y);
               },
               "Initial window position in desktop coordinates")
            ->type_size(2)
            ->type_name("X Y")};

    app.add_flag_callback(
        "--exit-when-ready",
        [&] { args.run_mode = RunMode::ExitWhenReady; },
        "Exit after the menu or level is ready (headless by default)");

    app.require_subcommand(0, 1);
    auto* const benchmark{simulation_benchmark::add_benchmark_command(app, args.benchmark)};
    benchmark->callback([&] { args.command = CliCommand::Benchmark; });
    auto* const play{
        app.add_subcommand("play", "Play a level from its authored viewpoint")->fallthrough()};
    play->add_option("level", args.play.level, "S7 level path")->required();
    play->callback([&] { args.command = CliCommand::Play; });

    auto* const observe{
        app.add_subcommand("observe", "Watch a level in the battle viewer")->fallthrough()};
    observe->add_option("level", args.observe.level, "S7 level path")->required();
    observe
        ->add_option(
            "--position",
            [&](CLI::results_t const& values) {
                return parse_components(values, args.observe.camera.position);
            },
            "Initial world position (default 0 0 0)")
        ->type_size(3)
        ->type_name("X Y Z");
    observe
        ->add_option(
            "--orientation",
            [&](CLI::results_t const& values) {
                return parse_components(values, args.observe.camera.orientation);
            },
            "Initial rotation in degrees (default 0 0 0)")
        ->type_size(3)
        ->type_name("PITCH YAW ROLL");
    observe->callback([&] { args.command = CliCommand::Observe; });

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
        std::cout.flush();
        return ioj::err<CliResult>(exit_code);
    }

    return args;
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
