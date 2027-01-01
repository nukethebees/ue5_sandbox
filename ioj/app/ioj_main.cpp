#include "ioj_main.h"

#include "app/application.h"
#include "app/cli.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/window.h"
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/authoring/script_file.h>
#include <ioj/levels/level_definition.h>
#include <ioj/paths.h>
#include <ioj/profiling/executable_lifetime.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/window_position.h>
#include <ioj/strings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <optional>
#include <print>
#include <string_view>
#include <utility>

namespace ioj {
namespace {
struct SdlLifetime {
    ~SdlLifetime() { SDL_Quit(); }
};

auto file_failure(std::string_view path, FileError error) -> int {
    std::println(stderr, "{}: {} failed (Windows error {})", path, error.operation, error.code);
    return 1;
}

auto sdl_failure() -> int {
    std::println(stderr, "[Fatal, SdlError] {}", SDL_GetError());
    return 1;
}

auto select_level(FileManager& files,
                  std::string_view input,
                  std::string_view project,
                  bool benchmark) -> std::optional<std::string_view> {
    auto const id{files.register_path(input)};
    auto const absolute{
        input.starts_with("\\\\") || input.starts_with("//") ||
        (input.size() >= 3 && input[1] == ':' && (input[2] == '/' || input[2] == '\\'))};
    FrameArray<char> joined;
    auto selected{absolute || benchmark ? id
                                        : files.register_path(paths::join(project, input, joined))};
    auto file{files.open_read(selected)};
    if (!file && benchmark && !absolute) {
        if (!is_missing(file.error())) {
            auto const status{files.attributes(id)};
            if (!status || !status->directory()) {
                file_failure(input, file.error());
                return std::nullopt;
            }
        }

        selected = files.register_path(paths::join(project, input, joined));
        file = files.open_read(selected);
    }
    if (!file) {
        file_failure(files.path(selected), file.error());
        return std::nullopt;
    }

    FrameArray<char> buffer;
    auto const path{absolute_path(files.path(selected), buffer)};
    if (!path) {
        file_failure(files.path(selected), path.error());
        return std::nullopt;
    }

    return files.path(files.register_path(*path));
}

auto run_game(CliArgs const& args, std::string_view project_directory) -> int {
    auto const input{args.user_directory.empty()
                         ? std::string_view{R"(%LOCALAPPDATA%/NukeTheBees/ioj)"}
                         : args.user_directory};
    FrameArray<char> user_buffer;
    auto const user{absolute_path(input, user_buffer)};
    if (!user) {
        return file_failure(input, user.error());
    }

    s7::S7Sources sources;
    auto& files{sources.files()};
    FrameArray<char> settings_buffer;
    auto const preferences{
        files.register_path(paths::join(*user, "Config/preferences.scm", settings_buffer))};
    if (args.command == CliCommand::Reset) {
        if (auto result{files.remove_file(preferences)}; !result) {
            return file_failure(files.path(preferences), result.error());
        }
        return 0;
    }

    auto const benchmark{args.command == CliCommand::Benchmark};
    auto const level{benchmark                             ? args.benchmark.level_path
                     : args.command == CliCommand::Observe ? args.observe.level
                                                           : args.play.level};
    auto const path{select_level(files, level, project_directory, benchmark)};
    if (!path) {
        return 1;
    }

    Strings strings;
    auto ast{levels::authoring::read_script_file(sources, *path, std::nullopt, "level-definition")};
    auto definition{levels::authoring::parse_level(ast, ast.root, strings)};

    SDL_SetMainReady();
    SdlLifetime const sdl;
    Application application;
    if (args.launch_display_mode != LaunchDisplayMode::Headless) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            return sdl_failure();
        }

        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            return sdl_failure();
        }

        auto requested_mode{args.launch_display_mode};
        if (!requested_mode && args.initial_window_position != WindowPosition{}) {
            requested_mode = LaunchDisplayMode::Windowed;
        }

        auto window{Window::create()};
        auto const desktop{window.desktop_resolution()};

        FrameArray<char> scripts_buffer;
        auto const scripts{paths::join(project_directory, "LevelScripts", scripts_buffer)};
        PlayerSettings settings;
        settings.load(sources, scripts, preferences, desktop, requested_mode);

        if (auto display{
                initial_display(requested_mode, args.initial_window_size, settings.display())}) {
            if (display->mode == GameWindowMode::Windowed &&
                args.initial_window_position != WindowPosition{}) {
                window.set_position(args.initial_window_position);
            }

            settings.set_running_display(window.configure(*display));
        }

        application.presentation.emplace(std::move(window), std::move(settings));
    }

    application.run(args, definition);
    return 0;
}
}

auto main(int argc, char** argv) -> int {
    attach_parent_console();

    auto cli_args{parse_cli_args(argc, argv)};
    if (!cli_args) {
        return cli_args.error();
    }

    profiling::ExecutableLifetime const profiler{cli_args->profiling};
    auto const base{SDL_GetBasePath()};
    if (!base) {
        return sdl_failure();
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{paths::parent(base)};
    return run_game(*cli_args, paths::parent(paths::parent(binary_directory)));
}
}
