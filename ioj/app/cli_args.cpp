#include "app/cli_args.h"

#include "app/run_mode.h"
#include <ioj/expected.h>
#include <ioj/game_version.h>
#include <ioj/vector.h>

#include <CLI/CLI.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <expected>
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
auto parse_cli_args(int argc, char** argv) -> CliResult {
    CLI::App app{"Isle of Jebbers"};
    argv = app.ensure_utf8(argv);
    app.set_version_flag("--version", std::string{game_version()});

    CliArgs args{};
    std::string display_mode;
    app.add_option("--display-mode", display_mode, "Select the window mode (default windowed)")
        ->check(CLI::IsMember({"windowed", "windowed-on-top"}));

    auto* const exit_when_ready{app.add_flag_callback(
        "--exit-when-ready",
        [&] { args.run_mode = RunMode::ExitWhenReady; },
        "Exit after submitting the first level frame")};
    auto* const unpaced{app.add_flag_callback(
        "--unpaced",
        [&] { args.run_mode = RunMode::Unpaced; },
        "Advance one fixed tick per running frame")};
    unpaced->excludes(exit_when_ready);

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
    play->add_option("level", args.level, "S7 level path")->required();
    play->callback([&] { args.command = CliCommand::Play; });

    auto* const observe{
        app.add_subcommand("observe", "Watch a level in the battle viewer")->fallthrough()};
    observe->add_option("level", args.level, "S7 level path")->required();
    Vector3f orientation{};
    add_option(
        *observe, "--position", args.camera.position, "Initial world position (default 0 0 0)")
        ->check(validate_camera_component)
        ->type_name("X Y Z");
    add_option(
        *observe, "--orientation", orientation, "Initial rotation in degrees (default 0 0 0)")
        ->check(validate_camera_component)
        ->type_name("PITCH YAW ROLL");
    observe->callback([&] {
        args.command = CliCommand::Observe;
        args.camera.orientation = {orientation.x(), orientation.y(), orientation.z()};
    });

    try {
        app.parse(argc, argv);
        if (args.run_mode != RunMode::Play && args.command != CliCommand::Play &&
            args.command != CliCommand::Observe) {
            auto const* flag{args.run_mode == RunMode::Unpaced ? unpaced : exit_when_ready};
            throw CLI::ValidationError(flag->get_name(), "requires play or observe");
        }
    } catch (CLI::ParseError const& error) {
        auto const exit_code{app.exit(error)};
        std::fflush(stdout);
        return ioj::err<CliResult>(exit_code);
    }

    if (display_mode == "windowed-on-top") {
        args.display_mode = DisplayMode::WindowedOnTop;
    }
    return args;
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
