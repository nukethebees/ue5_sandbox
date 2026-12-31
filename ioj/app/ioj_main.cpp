#include "ioj_main.h"

#include "app/application.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/cli.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/game_paths.h"
#include "app/headless.h"
#include "app/run_mode.h"
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/paths.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiling/executable_lifetime.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/window_position.h>
#include <ioj/strings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <exception>
#include <expected>
#include <format>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif

namespace ioj {
namespace {
struct SdlLifetime {
    ~SdlLifetime() { SDL_Quit(); }
};

auto reset_player_data(PlayerResets targets,
                       FileManager& files,
                       FileId settings_path,
                       FileId save_directory,
                       ApplicationErrors& errors) noexcept -> std::optional<ErrorHandle> {
    if (targets.preferences()) {
        if (auto result{files.remove_file(settings_path)}; !result) {
            return errors.add_file_error(files.path(settings_path), result.error());
        }
    }

    if (targets.profiles()) {
        if (auto result{files.remove_tree(save_directory)}; !result) {
            return errors.add_file_error(files.path(save_directory), result.error());
        }
    }

    return std::nullopt;
}

auto select_level(FileManager& files,
                  ApplicationErrors& errors,
                  FileId& id,
                  std::string_view project,
                  bool benchmark) noexcept -> std::optional<ErrorHandle> {
    auto const input{files.path(id)};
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
                return errors.add_file_error(input, file.error());
            }
        }

        selected = files.register_path(paths::join(project, input, joined));
        file = files.open_read(selected);
    }
    if (!file) {
        return errors.add_file_error(files.path(selected), file.error());
    }

    FrameArray<char> buffer;
    auto const path{absolute_path(files.path(selected), buffer)};
    if (!path) {
        return errors.add_file_error(files.path(selected), path.error());
    }

    id = files.register_path(*path);

    return {};
}

auto game_project_directory(ApplicationErrors& errors) noexcept
    -> std::expected<std::string_view, ErrorHandle> {
    auto const base{SDL_GetBasePath()};
    if (!base) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::LocateFiles, SDL_GetError())};
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{paths::parent(base)};
    return paths::parent(paths::parent(binary_directory));
}

auto run_game(CliArgs args,
              std::string_view project_directory,
              Strings& strings,
              ApplicationErrors& errors) -> std::optional<ErrorHandle> {
    using enum ApplicationErrorKind;

    FileManager files;
    GamePaths game_paths;
    if (auto error{game_paths.setup(strings, files, errors, args, project_directory)}) {
        return error;
    }

    try {
        auto const benchmark{args.command == CliCommand::Benchmark};
        if (benchmark || args.command == CliCommand::Observe || args.command == CliCommand::Play) {
            auto& level{benchmark                             ? args.benchmark.level_path
                        : args.command == CliCommand::Observe ? args.observe.level
                                                              : args.play.level};
            auto level_id{files.register_path(level)};
            if (auto error{select_level(files, errors, level_id, project_directory, benchmark)}) {
                return error;
            }

            level = files.path(level_id);
            if (benchmark && args.launch_display_mode == LaunchDisplayMode::Headless) {
                if (auto result{run_headless(args.benchmark, level)}; !result) {
                    return errors.fatal(LoadLevel, result.error());
                }
                return std::nullopt;
            }
        }

        auto const save_directory{strings.view(game_paths.save_directory())};
        auto const settings_path{strings.view(game_paths.preferences_path())};
        if (args.command == CliCommand::Reset) {
            return reset_player_data(args.resets,
                                     files,
                                     files.register_path(settings_path.as_view()),
                                     files.register_path(save_directory.as_view()),
                                     errors);
        }

        auto const scripts_directory{strings.view(game_paths.scripts_directory())};
        auto profile_manager{
            ProfileManager::open(save_directory.as_view(), scripts_directory.as_view())};
        if (!profile_manager) {
            return errors.fatal(
                OpenProfiles,
                std::format("{} in {}", profile_manager.error(), save_directory.as_view()));
        }

        SDL_SetMainReady();
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SdlLifetime const sdl;
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            return errors.fatal(InitializeSdl, SDL_GetError());
        }

        auto requested_mode{args.launch_display_mode};
        if (!requested_mode && args.initial_window_position != WindowPosition{}) {
            requested_mode = LaunchDisplayMode::Windowed;
        }

        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            return errors.fatal(InitializeSdl, SDL_GetError());
        }

        auto window{Window::create()};
        if (!window) {
            return errors.fatal(ConfigureWindow, window.error());
        }

        auto desktop{window->desktop_resolution()};
        if (!desktop) {
            return errors.fatal(ConfigureWindow, desktop.error());
        }

        auto const position_path{strings.view(game_paths.window_position_path())};
        s7::S7Sources sources;
        PlayerSettings settings;
        if (auto result{settings.load(sources,
                                      scripts_directory.as_view(),
                                      sources.files().register_path(settings_path.as_view()),
                                      *desktop,
                                      requested_mode)};
            !result) {
            return errors.fatal(LoadSettings, result.error());
        }

        if (auto display{initial_display(
                requested_mode, args.initial_window_size, settings.saved_display())}) {
            if (display->mode == GameWindowMode::Windowed) {
                if (auto result{
                        window->restore_position(args.files,
                                                 files.register_path(position_path.as_view()),
                                                 args.initial_window_position)};
                    !result) {
                    return errors.fatal(ConfigureWindow, result.error());
                }
            }

            auto actual{window->configure(*display)};
            if (!actual) {
                return errors.fatal(ConfigureWindow, actual.error());
            }

            settings.set_running_display(*actual);
        }

        if (settings.application().print_save_data) {
            std::println("Native save profile {}: {} profiles, {} outcomes",
                         profile_manager->active_profile_id(),
                         profile_manager->profile_ids().size(),
                         profile_manager->active_records().size());
        }

        Application application{errors,
                                std::move(*window),
                                std::move(sources),
                                std::move(settings),
                                std::move(*profile_manager),
                                std::move(game_paths),
                                scripts_directory.as_view(),
                                settings_path.as_view(),
                                position_path.as_view(),
                                args.command == CliCommand::Benchmark ? RunMode::Benchmark
                                                                      : RunMode::Play};

        application.run(args);
        return std::nullopt;
    } catch (std::exception const& error) {
        return errors.fatal(ApplicationErrorKind::UnexpectedException, error.what());
    }
}
}

auto main(int argc, char** argv) -> int {
    attach_parent_console();

    Strings strings;
    ApplicationErrors errors{strings};

    auto cli_args{parse_cli_args(argc, argv)};
    if (!cli_args) {
        return cli_args.error();
    }

    profiling::ExecutableLifetime const profiler{cli_args->profiling};
    auto const directory{game_project_directory(errors)};
    if (directory) {
        run_game(std::move(*cli_args), *directory, strings, errors);
    }

    errors.report();
    return errors.has_fatal() ? 1 : 0;
}
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
