#include "player/cli_args.h"

#include "player/cli.h"
#include "player/run_mode.h"
#include <ioj/build_configuration.h>
#include <ioj/expected.h>
#include <ioj/game_version.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>

#include <CLI/CLI.hpp>

#include <charconv>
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
}

// Parse UTF-8 arguments before starting the engine.
auto parse_cli_args(int argc, char** argv) -> CliResult {
    CLI::App app{"Isle of Jebbers player"};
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

    app.add_flag_callback(
        "--exit-when-ready",
        [&] { args.run_mode = RunMode::ExitWhenReady; },
        "Exit after the menu or level is ready (headless by default)");

    app.add_option(
        "--level", args.level_path, "S7 level (absolute or relative to the staged project)");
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

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        app.parse(argc, argv);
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
