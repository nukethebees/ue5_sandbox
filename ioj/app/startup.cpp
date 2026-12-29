#include "app/startup.h"

#include "app/application.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/headless.h"
#include "app/run_mode.h"
#include <ioj/build_configuration.h>
#include <ioj/files.h>
#include <ioj/paths.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/window_position.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <expected>
#include <filesystem>
#include <format>
#include <memory>
#include <memory_resource>
#include <print>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
struct SdlLifetime {
    ~SdlLifetime() { SDL_Quit(); }
};

void reset_player_data(PlayerResets targets,
                       std::filesystem::path const& settings_path,
                       std::filesystem::path const& save_directory,
                       ApplicationErrors& errors) {
    std::error_code error;
    if (targets.preferences()) {
        std::filesystem::remove(settings_path, error);
        if (error) {
            errors.fatal(ApplicationErrorKind::LoadSettings,
                         std::format("Removing preferences {}: {}",
                                     path_to_utf8(settings_path),
                                     error.message()));
            return;
        }
    }

    if (targets.profiles()) {
        std::filesystem::remove_all(save_directory, error);
        if (error) {
            errors.fatal(ApplicationErrorKind::OpenProfiles,
                         std::format("Removing profile saves {}: {}",
                                     path_to_utf8(save_directory),
                                     error.message()));
        }
    }
}

}
auto game_project_directory(ApplicationErrors& errors)
    -> std::expected<std::filesystem::path, ErrorHandle> {
    auto const base{SDL_GetBasePath()};
    if (!base) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::LocateFiles, SDL_GetError())};
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{
        std::filesystem::path{reinterpret_cast<char8_t const*>(base)}.parent_path()};
    return binary_directory.parent_path().parent_path();
}

void run_game(CliArgs args,
              std::filesystem::path const& project_directory,
              ApplicationErrors& errors) {
    using enum ApplicationErrorKind;

    if (args.command == CliCommand::Benchmark) {
        auto& path{args.benchmark.level_path};
        path = std::filesystem::is_regular_file(path) ? std::filesystem::absolute(path)
                                                      : project_directory / path;
        if (args.launch_display_mode == LaunchDisplayMode::Headless) {
            if (auto result{run_headless(args.benchmark)}; !result) {
                errors.fatal(LoadLevel, result.error());
            }
            return;
        }
    }

    if (!args.user_directory.empty()) {
        args.user_directory = std::filesystem::absolute(args.user_directory);
    }

    if (args.command == CliCommand::Observe || args.command == CliCommand::Play) {
        auto& level_path{args.command == CliCommand::Observe ? args.observe.level
                                                             : args.play.level};
        level_path = (project_directory / level_path).lexically_normal();
        if (!std::filesystem::is_regular_file(level_path)) {
            errors.fatal(LoadLevel,
                         std::format("Level file does not exist: {}", path_to_utf8(level_path)));
            return;
        }
    }

    auto const scripts_directory{paths::level_scripts(project_directory)};
    auto local_data{local_app_data()};
    if (!local_data) {
        errors.fatal(LocateFiles, local_data.error());
        return;
    }

    auto const settings_path{paths::personal_preferences(args.user_directory, *local_data)};
    auto const save_directory{
        paths::profile_saves(project_directory, args.user_directory, *local_data, shipping)};

    if (args.command == CliCommand::Reset) {
        return reset_player_data(args.resets, settings_path, save_directory, errors);
    }

    auto profile_manager{ProfileManager::open(save_directory, scripts_directory)};
    if (!profile_manager) {
        errors.fatal(
            OpenProfiles,
            std::format("{} in {}", profile_manager.error(), path_to_utf8(save_directory)));
        return;
    }

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SdlLifetime const sdl;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        errors.fatal(InitializeSdl, SDL_GetError());
        return;
    }

    auto requested_mode{args.launch_display_mode};
    if (!requested_mode && args.initial_window_position != WindowPosition{}) {
        requested_mode = LaunchDisplayMode::Windowed;
    }

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        errors.fatal(InitializeSdl, SDL_GetError());
        return;
    }

    auto window{Window::create(paths::window_position(settings_path.parent_path()))};
    if (!window) {
        errors.fatal(ConfigureWindow, window.error());
        return;
    }

    auto desktop{window->desktop_resolution()};
    if (!desktop) {
        errors.fatal(ConfigureWindow, desktop.error());
        return;
    }

    s7::S7Sources sources;
    PlayerSettings settings;
    if (auto result{
            settings.load(sources, scripts_directory, settings_path, *desktop, requested_mode)};
        !result) {
        errors.fatal(LoadSettings, result.error());
        return;
    }

    if (auto display{
            initial_display(requested_mode, args.initial_window_size, settings.saved_display())}) {
        if (display->mode == GameWindowMode::Windowed) {
            if (auto result{window->restore_position(args.initial_window_position)}; !result) {
                errors.fatal(ConfigureWindow, result.error());
                return;
            }
        }

        auto actual{window->configure(*display)};
        if (!actual) {
            errors.fatal(ConfigureWindow, actual.error());
            return;
        }

        settings.set_running_display(*actual);
    }

    if (settings.application().print_save_data) {
        std::println("Native save profile {}: {} profiles, {} outcomes",
                     profile_manager->active_profile_id(),
                     profile_manager->profile_ids().size(),
                     profile_manager->active_records().size());
    }

    auto arguments{
        engine_arguments(project_directory, settings.launch_display_mode(), args.user_directory)};
    if (settings.application().frame_log_footer) {
        arguments += L" -IojFrameLogFooter";
    }

    Application application{errors,
                            *std::pmr::new_delete_resource(),
                            std::move(*window),
                            std::move(sources),
                            std::move(settings),
                            std::move(*profile_manager),
                            scripts_directory,
                            args.command == CliCommand::Benchmark ? RunMode::Benchmark
                                                                  : RunMode::Play};
    application.run(arguments, args);
}
}
