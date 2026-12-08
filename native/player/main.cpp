#include "player/application.h"
#include "player/application_errors.h"
#include "player/cli.h"
#include "player/cli_args.h"
#include "player/run_mode.h"
#include "player/startup_timings.h"
#include <ioj/build_configuration.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/window_position.h>

#include <sandbox/simulation_benchmark/benchmark_runner.hpp>
#include <sbx/memory_resource.h>

#include <oneapi/tbb/task_group.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <exception>
#include <format>
#include <iterator>
#include <memory>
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

auto run_player(CliArgs args, ApplicationErrors& errors, StartupTimings& timings)
    -> ApplicationResult {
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

    CliOutputFile benchmark_output{nullptr, &std::fclose};
    if (args.command == CliCommand::Benchmark) {
        auto output{open_benchmark_output(args.launch_display_mode != LaunchDisplayMode::Headless)};
        if (!output) {
            return std::unexpected{errors.add(LocateFiles, std::move(output.error()))};
        }
        benchmark_output = std::move(*output);
        args.benchmark.output = benchmark_output.get();
        auto& path{args.benchmark.level_path};
        path = std::filesystem::is_regular_file(path) ? std::filesystem::absolute(path)
                                                      : project_directory / path;
        if (args.launch_display_mode == LaunchDisplayMode::Headless) {
            if (simulation_benchmark::run_headless(args.benchmark) != 0) {
                return std::unexpected{errors.add(LoadLevel, "Headless benchmark failed")};
            }
            return {};
        }
    } else if (args.command != CliCommand::Menu) {
        auto& level_path{args.command == CliCommand::Observe ? args.observe.level
                                                             : args.play.level};
        level_path = (project_directory / level_path).lexically_normal();
        if (!std::filesystem::is_regular_file(level_path)) {
            return std::unexpected{errors.add(
                LoadLevel, std::format("Level file does not exist: {}", path_to_utf8(level_path)))};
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

    timings.mark("Locate player files");
    auto profile_manager{open_profiles(project_directory, args.user_directory, *local_data)};
    if (!profile_manager) {
        return std::unexpected{errors.add(OpenProfiles, std::move(profile_manager.error()))};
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
        auto const catalog_path{scripts_directory / "catalog.scm"};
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
    auto window{Window::create(settings_path.parent_path() / "window-position.txt")};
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
                            std::move(initial_catalog),
                            args.run_mode};
    timings.mark("Prepare application and input");
    return application.run(arguments, args, timings);
}
}
}
auto main(int argc, char** argv) -> int {
    using namespace ioj;
    auto const main_entry{shipping ? StartupTimings::Clock::time_point{}
                                   : StartupTimings::Clock::now()};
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

        if (cli_args->command == CliCommand::Benchmark) {
            prepare_cli_stdout();
        }

        StartupTimings timings{main_entry, !cli_args->startup_trace.empty()};
        timings.mark("Parse command line");
        if (auto result{run_player(std::move(*cli_args), errors, timings)}; !result) {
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
