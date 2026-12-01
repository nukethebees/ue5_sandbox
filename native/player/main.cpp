#include "player/application.h"
#include "player/application_errors.h"
#include "player/cli_args.h"
#include "player/run_mode.h"
#include <ioj/build_configuration.h>
#include <ioj/files.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/settings/launch_display_mode.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <utility>

namespace ioj {
namespace {
struct SdlLifetime {
    ~SdlLifetime() { SDL_Quit(); }
};

auto user_settings_path(std::filesystem::path const& user_directory,
                        std::filesystem::path const& editor_scripts_directory,
                        std::filesystem::path const& local_data) -> std::filesystem::path {
    if (!user_directory.empty()) {
        return user_directory / "Config/preferences.scm";
    }

    if (!editor_scripts_directory.empty()) {
        return editor_scripts_directory / "Settings/preferences.scm";
    }

    return local_data / "IsleOfJebbers/Config/preferences.scm";
}

auto open_profiles(std::filesystem::path const& project_directory,
                   std::filesystem::path const& user_directory,
                   std::filesystem::path const& local_data)
    -> std::expected<profiles::ProfileManager, std::string> {
    auto user_root{project_directory};
    if (!user_directory.empty()) {
        user_root = user_directory;
    } else if (shipping ||
               std::filesystem::is_regular_file(project_directory.parent_path() /
                                                "Engine/Build/InstalledProjectBuild.txt")) {
        user_root = local_data / "Sandbox";
    }

    auto const save_directory{user_root / "Saved/SaveGames"};
    auto manager{profiles::ProfileManager::open(save_directory)};
    if (!manager) {
        return std::unexpected{
            std::format("{} in {}", manager.error(), path_to_utf8(save_directory))};
    }

    return manager;
}

auto run_player(CliArgs args, ApplicationErrors& errors) -> ApplicationResult {
    using enum ApplicationError;

    auto const base{SDL_GetBasePath()};
    if (!base) {
        return std::unexpected{errors.add(LocateFiles, SDL_GetError())};
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{
        std::filesystem::path{reinterpret_cast<char8_t const*>(base)}.parent_path()};
    auto const project_directory{binary_directory.parent_path().parent_path()};

    if (!args.user_directory.empty()) {
        args.user_directory = std::filesystem::absolute(args.user_directory);
    }

    if (!args.editor_scripts_directory.empty()) {
        args.editor_scripts_directory = std::filesystem::absolute(args.editor_scripts_directory);
    }

    if (!args.level_path.empty()) {
        args.level_path = (project_directory / args.level_path).lexically_normal();
        if (!std::filesystem::is_regular_file(args.level_path)) {
            return std::unexpected{errors.add(
                LoadLevel,
                std::format("Level file does not exist: {}", path_to_utf8(args.level_path)))};
        }
    }

    auto const scripts_directory{args.editor_scripts_directory.empty()
                                     ? project_directory / "LevelScripts"
                                     : args.editor_scripts_directory};
    auto local_data{local_app_data()};
    if (!local_data) {
        return std::unexpected{errors.add(LocateFiles, std::move(local_data.error()))};
    }

    auto const settings_path{
        user_settings_path(args.user_directory, args.editor_scripts_directory, *local_data)};

    auto profile_manager{open_profiles(project_directory, args.user_directory, *local_data)};
    if (!profile_manager) {
        return std::unexpected{errors.add(OpenProfiles, std::move(profile_manager.error()))};
    }

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SdlLifetime const sdl;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        return std::unexpected{errors.add(InitializeSdl, SDL_GetError())};
    }
    auto window{Window::create()};
    if (!window) {
        return std::unexpected{errors.add(ConfigureWindow, std::move(window.error()))};
    }

    auto desktop{window->desktop_resolution()};
    if (!desktop) {
        return std::unexpected{errors.add(ConfigureWindow, std::move(desktop.error()))};
    }

    auto requested_mode{args.launch_display_mode};
    if (!requested_mode && args.run_mode == RunMode::ExitWhenReady) {
        requested_mode = LaunchDisplayMode::Headless;
    }

    PlayerSettings settings;
    if (auto result{settings.load(scripts_directory, settings_path, *desktop, requested_mode)};
        !result) {
        return std::unexpected{errors.add(LoadSettings, std::move(result.error()))};
    }

    if (auto display{
            initial_display(requested_mode, args.initial_window_size, settings.saved_display())}) {
        auto actual{window->configure(*display)};
        if (!actual) {
            return std::unexpected{errors.add(ConfigureWindow, std::move(actual.error()))};
        }

        settings.set_running_display(*actual);
    }

    if (settings.application().print_save_data()) {
        std::println("Native save profile {}: {} profiles, {} outcomes",
                     profile_manager->active_profile_id(),
                     profile_manager->profile_ids().size(),
                     profile_manager->active_records().size());
    }

    auto const arguments{
        engine_arguments(project_directory, settings.launch_display_mode(), args.user_directory)};
    Application application{errors,
                            std::move(*window),
                            std::move(settings),
                            std::move(*profile_manager),
                            scripts_directory,
                            args.run_mode};
    return application.run(arguments, args.level_path);
}
}
}
auto main(int argc, char** argv) -> int {
    using namespace ioj;
    ApplicationErrors errors;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        auto cli_args{parse_cli_args(argc, argv)};
        if (!cli_args) {
            return cli_args.error();
        }

        if (auto result{run_player(std::move(*cli_args), errors)}; !result) {
            errors.print_fatal(result.error());
            return 1;
        }

        return 0;
    } catch (std::exception const& error) {
        errors.print_fatal(errors.add(ApplicationError::UnexpectedException, error.what()));
        return 1;
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
