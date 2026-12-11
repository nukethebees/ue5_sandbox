#include "player/startup.h"

#include "player/application.h"
#include "player/application_errors.h"
#include "player/cli_args.h"
#include "player/engine.h"
#include "player/run_mode.h"
#include "player/startup_timings.h"
#include <ioj/build_configuration.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/paths.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/window_position.h>

#include <sbx/memory_resource.h>

#include <oneapi/tbb/task_group.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <expected>
#include <filesystem>
#include <format>
#include <iterator>
#include <memory>
#include <print>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
struct SdlLifetime {
    ~SdlLifetime() { SDL_Quit(); }
};

auto reset_player_data(FieldMask<PlayerReset, 2> targets,
                       std::filesystem::path const& settings_path,
                       std::filesystem::path const& save_directory,
                       ApplicationErrors& errors) -> ApplicationResult {
    std::error_code error;
    if (targets.has(PlayerReset::Preferences)) {
        std::filesystem::remove(settings_path, error);
        if (error) {
            return std::unexpected{errors.add(ApplicationError::LoadSettings,
                                              std::format("Removing preferences {}: {}",
                                                          path_to_utf8(settings_path),
                                                          error.message()))};
        }
    }

    if (targets.has(PlayerReset::Profiles)) {
        std::filesystem::remove_all(save_directory, error);
        if (error) {
            return std::unexpected{errors.add(ApplicationError::OpenProfiles,
                                              std::format("Removing profile saves {}: {}",
                                                          path_to_utf8(save_directory),
                                                          error.message()))};
        }
    }

    return {};
}

}
auto player_project_directory(ApplicationErrors& errors)
    -> std::expected<std::filesystem::path, ErrorHandle> {
    auto const base{SDL_GetBasePath()};
    if (!base) {
        return std::unexpected{errors.add(ApplicationError::LocateFiles, SDL_GetError())};
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{
        std::filesystem::path{reinterpret_cast<char8_t const*>(base)}.parent_path()};
    return binary_directory.parent_path().parent_path();
}

auto run_player(CliArgs args,
                std::filesystem::path const& project_directory,
                ApplicationErrors& errors,
                StartupTimings& timings) -> ApplicationResult {
    using enum ApplicationError;

    if (!args.user_directory.empty()) {
        args.user_directory = std::filesystem::absolute(args.user_directory);
    }

    if (!args.editor_scripts_directory.empty()) {
        args.editor_scripts_directory = std::filesystem::absolute(args.editor_scripts_directory);
    }

    if (args.command == CliCommand::Observe || args.command == CliCommand::Play) {
        auto& level_path{args.command == CliCommand::Observe ? args.observe.level
                                                             : args.play.level};
        level_path = (project_directory / level_path).lexically_normal();
        if (!std::filesystem::is_regular_file(level_path)) {
            return std::unexpected{errors.add(
                LoadLevel, std::format("Level file does not exist: {}", path_to_utf8(level_path)))};
        }
    }

    auto const scripts_directory{args.editor_scripts_directory.empty()
                                     ? paths::level_scripts(project_directory)
                                     : args.editor_scripts_directory};
    auto local_data{local_app_data()};
    if (!local_data) {
        return std::unexpected{errors.add(LocateFiles, std::move(local_data.error()))};
    }

    auto const settings_path{paths::personal_preferences(
        args.user_directory, args.editor_scripts_directory, *local_data)};

    auto const save_directory{
        paths::profile_saves(project_directory, args.user_directory, *local_data, shipping)};
    timings.mark("Locate player files");

    if (args.command == CliCommand::Reset) {
        return reset_player_data(args.resets, settings_path, save_directory, errors);
    }

    auto profile_manager{profiles::ProfileManager::open(save_directory)};
    if (!profile_manager) {
        return std::unexpected{errors.add(
            OpenProfiles,
            std::format("{} in {}", profile_manager.error(), path_to_utf8(save_directory)))};
    }

    timings.mark("Open profiles");
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SdlLifetime const sdl;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return std::unexpected{errors.add(InitializeSdl, SDL_GetError())};
    }

    timings.mark("Initialize SDL video");
    auto requested_mode{args.launch_display_mode};
    if (!requested_mode) {
        if (args.initial_window_position != WindowPosition{}) {
            requested_mode = LaunchDisplayMode::Windowed;
        } else if (args.run_mode == RunMode::ExitWhenReady) {
            requested_mode = LaunchDisplayMode::Headless;
        }
    }
    auto const needs_gamepads{args.run_mode != RunMode::ExitWhenReady ||
                              requested_mode != LaunchDisplayMode::Headless};

    std::unique_ptr<levels::authoring::CatalogReadResult> initial_catalog;
    oneapi::tbb::task_group catalog_load;
    catalog_load.run([&] {
        auto const catalog_path{paths::catalog(scripts_directory)};
        initial_catalog = std::make_unique<levels::authoring::CatalogReadResult>(
            levels::authoring::DefinitionReader{}.read_root_file(catalog_path));
    });
    auto const gamepads_ready{!needs_gamepads || SDL_InitSubSystem(SDL_INIT_GAMEPAD)};
    catalog_load.wait();
    if (!gamepads_ready) {
        return std::unexpected{errors.add(InitializeSdl, SDL_GetError())};
    }

    timings.mark(needs_gamepads ? "Initialize SDL gamepads and read level catalog"
                                : "Read level catalog");
    auto window{Window::create(paths::window_position(settings_path.parent_path()))};
    if (!window) {
        return std::unexpected{errors.add(ConfigureWindow, std::move(window.error()))};
    }

    timings.mark("Create hidden window");
    auto desktop{window->desktop_resolution()};
    if (!desktop) {
        return std::unexpected{errors.add(ConfigureWindow, std::move(desktop.error()))};
    }

    timings.mark("Query desktop resolution");
    PlayerSettings settings;
    if (auto result{settings.load(scripts_directory, settings_path, *desktop, requested_mode)};
        !result) {
        return std::unexpected{errors.add(LoadSettings, std::move(result.error()))};
    }

    timings.mark("Load settings");
    if (auto display{
            initial_display(requested_mode, args.initial_window_size, settings.saved_display())}) {
        if (display->mode == GameWindowMode::Windowed) {
            if (auto result{window->restore_position(args.initial_window_position)}; !result) {
                return std::unexpected{errors.add(ConfigureWindow, std::move(result.error()))};
            }
        }

        auto actual{window->configure(*display)};
        if (!actual) {
            return std::unexpected{errors.add(ConfigureWindow, std::move(actual.error()))};
        }

        settings.set_running_display(*actual);
    }

    timings.mark("Configure display");
    if (args.command != CliCommand::Benchmark && settings.application().flags.print_save_data()) {
        std::println("Native save profile {}: {} profiles, {} outcomes",
                     profile_manager->active_profile_id(),
                     profile_manager->profile_ids().size(),
                     profile_manager->active_records().size());
    }

    auto arguments{
        engine_arguments(project_directory, settings.launch_display_mode(), args.user_directory)};
    if (args.command == CliCommand::Benchmark) {
        arguments += L" -NoConsole";
    }
    if constexpr (!shipping) {
        if (!args.startup_trace.empty()) {
            std::format_to(std::back_inserter(arguments),
                           L" -trace=cpu,frame,bookmark,loadtime,file -tracefile=\"{}\"",
                           std::filesystem::absolute(args.startup_trace).native());
        }
    }

    Application application{errors,
                            *sbx::memory::mimalloc_resource(),
                            std::move(*window),
                            std::move(settings),
                            std::move(*profile_manager),
                            scripts_directory,
                            settings_path.parent_path(),
                            std::move(initial_catalog),
                            args.run_mode};
    timings.mark("Prepare application and input");
    return application.run(arguments, args, timings);
}
}
