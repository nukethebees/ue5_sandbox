#include "app/cli_args.h"

#include <ioj/expected.h>
#include <ioj/file_manager.h>
#include <ioj/game_version.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_position.h>
#include <ioj/vector.h>

#include <CLI/CLI.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <format>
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

auto add_path_option(CLI::App& app,
                     std::string name,
                     FileManager& files,
                     FileId& id,
                     std::string description) -> CLI::Option* {
    return app
        .add_option(
            std::move(name),
            [&](CLI::results_t const& values) {
                id = files.register_path(values.front());
                return true;
            },
            std::move(description))
        ->type_name("PATH");
}

void add_game_options(CLI::App& app, CliArgs& args, Vector3f& orientation) {
    app.set_version_flag("--version", std::string{game_version()});
    app.add_option(
           "--window-size",
           [&](CLI::results_t const& values) {
               args.initial_window_size = parse_resolution(values.front());
               return args.initial_window_size.has_value();
           },
           "Initial client size for windowed mode")
        ->type_name("WIDTHxHEIGHT");

    app.add_option<WindowPosition, std::array<int, 2>>(
           "--window-position",
           args.initial_window_position,
           "Initial window position in desktop coordinates")
        ->transform(CLI::Validator{normalize_window_coordinate, ""})
        ->type_name("X Y");

    app.require_subcommand(0, 1);
    auto* const reset{app.add_subcommand("reset", "Delete selected player data and exit")
                          ->fallthrough()
                          ->require_subcommand(1, 2)};
    reset->add_subcommand("preferences", "Delete personal preferences")->callback([&] {
        args.resets.set_preferences(true);
    });
    reset->add_subcommand("profiles", "Delete saved profiles, backups, and profile selection")
        ->callback([&] { args.resets.set_profiles(true); });
    reset->callback([&] { args.command = CliCommand::Reset; });

    auto* const play{
        app.add_subcommand("play", "Play a level from its authored viewpoint")->fallthrough()};
    add_path_option(*play, "level", args.files, args.play.level, "S7 level path")->required();
    play->callback([&] { args.command = CliCommand::Play; });

    auto* const observe{
        app.add_subcommand("observe", "Watch a level in the battle viewer")->fallthrough()};
    add_path_option(*observe, "level", args.files, args.observe.level, "S7 level path")->required();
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

    add_path_option(app,
                    "--user-dir",
                    args.files,
                    args.user_directory,
                    "Use this directory for Unreal saves and personal preferences");
}
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
// Parse UTF-8 arguments before starting the engine.
auto parse_cli_args(int argc, char** argv, CliTarget target) -> CliResult {
    CLI::App app{"Isle of Jebbers"};
    argv = app.ensure_utf8(argv);
    CliArgs args{};
    if constexpr (profiling::available) {
        app.add_flag("--profiling", args.profiling, "Enable Tracy profiling")
            ->disable_flag_override();
    }

    auto* const benchmark{
        app.add_subcommand("benchmark", "Run a level for a fixed simulation duration")
            ->fallthrough()};
    auto* const level{
        add_path_option(
            *benchmark, "--level", args.files, args.benchmark.level_path, "S7 level path")
            ->required()};
    benchmark
        ->add_option("--seconds", args.benchmark.simulated_seconds, "In-game seconds to simulate")
        ->required();
    benchmark->add_option("--game-speed", args.benchmark.game_speed, "Simulation speed multiplier")
        ->check(CLI::Range(1, 100));
    benchmark->callback([&] { args.command = CliCommand::Benchmark; });

    Vector3f orientation{};
    auto* const display_mode{app.add_option(
        "--display-mode",
        [&](CLI::results_t const& values) {
            args.launch_display_mode = try_parse_serialized_launch_display_mode(values.front());
            return args.launch_display_mode.has_value();
        },
        "Select the initial display mode")};
    if (target == CliTarget::Headless) {
        app.require_subcommand(1, 1);
        display_mode->check(CLI::IsMember({"headless"}));
        level->check([&args](std::string const& path) -> std::string {
            if (auto file{args.files.open_read(args.files.register_path(path))}; !file) {
                return std::format("{}: {} failed (Windows error {})",
                                   path,
                                   file.error().operation,
                                   file.error().code);
            }

            return {};
        });
    } else {
        display_mode->type_name("{headless,windowed,borderless}");
        add_game_options(app, args, orientation);
    }

    try {
        app.parse(argc, argv);
        if (args.command == CliCommand::MainMenu &&
            args.launch_display_mode == LaunchDisplayMode::Headless) {
            throw CLI::ValidationError("--display-mode", "the main menu requires a visible window");
        }
        if (target == CliTarget::Game && app.count("--window-position") &&
            args.launch_display_mode && *args.launch_display_mode != LaunchDisplayMode::Windowed) {
            throw CLI::ValidationError("--window-position", "requires a windowed display");
        }
        if (args.command == CliCommand::Benchmark &&
            (!std::isfinite(args.benchmark.simulated_seconds) ||
             args.benchmark.simulated_seconds <= 0.0)) {
            throw CLI::ValidationError("--seconds", "expected a finite positive duration");
        }
        if (args.initial_window_size && args.launch_display_mode != LaunchDisplayMode::Windowed) {
            throw CLI::ValidationError("--window-size", "requires --display-mode windowed");
        }
    } catch (CLI::ParseError const& error) {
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
