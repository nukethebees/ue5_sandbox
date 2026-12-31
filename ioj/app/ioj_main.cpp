#include "ioj_main.h"

#include "app/application.h"
#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/cli.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/game_paths.h"
#include "app/run_mode.h"
#include <ioj/constrained_numbers.h>
#include <ioj/duration.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/paths.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiling/executable_lifetime.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/window_position.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/strings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <exception>
#include <expected>
#include <format>
#include <optional>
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
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{paths::parent(base)};
    return paths::parent(paths::parent(binary_directory));
}

auto compilation_error(levels::LevelCompilationErrors const& messages) -> std::string {
    std::string result;
    for (auto const& message : messages) {
        if (!result.empty()) {
            result.push_back('\n');
        }
        result.append(message);
    }
    return result;
}

auto run_headless(BenchmarkArgs const& args) -> std::expected<void, std::string> {
    s7::S7Sources sources;
    auto source{s7::S7FileIndex::Invalid};
    auto definition{
        levels::authoring::read_script_file(
            sources, args.level_path, std::nullopt, "level-definition", nullptr, &source)
            .and_then([&](s7::Ast const& ast) {
                return levels::with_source_path(levels::authoring::parse_level(ast, ast.root),
                                                sources.path(source));
            })};
    if (!definition) {
        return std::unexpected{levels::format_diagnostics(definition.error())};
    }

    sim::LevelRunTiming const timing{.time_scale = PositiveFinite<double>::make(args.game_speed)};
    auto built{sim::make_level_simulation_init_data(*definition, sim::LevelSimInitData{}, timing)};
    if (!built) {
        return std::unexpected{compilation_error(built.error())};
    }

    std::optional<sim::LevelResult> result;
    sim::LevelSim simulation{std::move(*built), result};
    if (result) {
        return {};
    }

    auto const& clock{simulation.clock()};
    auto const ticks{
        levels::compile_timer_duration(Duration::make(args.simulated_seconds), clock.tick_rate())};
    if (!ticks) {
        return std::unexpected{compilation_error(ticks.error())};
    }

    simulation.queue_level_end(*ticks);
    simulation.start();
    while (!result) {
        result = simulation.advance(clock.tick_period());
    }
    return {};
}

auto open_profiles(std::string_view saves,
                   std::string_view scripts,
                   ApplicationErrors& errors) noexcept
    -> std::expected<ProfileManager, ErrorHandle> {
    try {
        auto profiles{ProfileManager::open(saves, scripts)};
        if (!profiles) {
            return std::unexpected{errors.fatal(ApplicationErrorKind::OpenProfiles,
                                                std::format("{} in {}", profiles.error(), saves))};
        }
        return std::move(*profiles);
    } catch (std::exception const& error) {
        return std::unexpected{
            errors.fatal(ApplicationErrorKind::UnexpectedException, error.what())};
    } catch (...) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::UnexpectedException,
                                            "Unexpected exception while opening profiles")};
    }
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
    }

    if (benchmark && args.launch_display_mode == LaunchDisplayMode::Headless) {
        try {
            if (auto result{run_headless(args.benchmark)}; !result) {
                return errors.fatal(LoadLevel, result.error());
            }
            return std::nullopt;
        } catch (std::exception const& error) {
            return errors.fatal(UnexpectedException, error.what());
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
        open_profiles(save_directory.as_view(), scripts_directory.as_view(), errors)};
    if (!profile_manager) {
        return profile_manager.error();
    }

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SdlLifetime const sdl;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return errors.fatal(SdlError, SDL_GetError());
    }

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        return errors.fatal(SdlError, SDL_GetError());
    }

    auto requested_mode{args.launch_display_mode};
    if (!requested_mode && args.initial_window_position != WindowPosition{}) {
        requested_mode = LaunchDisplayMode::Windowed;
    }

    auto const position_path{strings.view(game_paths.window_position_path())};

    auto window{Window::create(errors)};
    if (!window) {
        return window.error();
    }

    auto desktop{window->desktop_resolution(errors)};
    if (!desktop) {
        return desktop.error();
    }

    s7::S7Sources sources;
    PlayerSettings settings;
    auto const preferences{sources.files().register_path(settings_path.as_view())};
    try {
        if (auto result{settings.load(
                sources, scripts_directory.as_view(), preferences, *desktop, requested_mode)};
            !result) {
            return errors.fatal(LoadSettings, result.error());
        }
    } catch (std::exception const& error) {
        return errors.fatal(UnexpectedException, error.what());
    }

    if (auto display{
            initial_display(requested_mode, args.initial_window_size, settings.saved_display())}) {
        if (display->mode == GameWindowMode::Windowed) {
            if (auto error{window->restore_position(files,
                                                    files.register_path(position_path.as_view()),
                                                    args.initial_window_position,
                                                    errors)}) {
                return error;
            }
        }

        auto actual{window->configure(*display, errors)};
        if (!actual) {
            return actual.error();
        }

        settings.set_running_display(*actual);
    }

    if (settings.application().print_save_data) {
        std::printf("Native save profile %s: %zu profiles, %zu outcomes\n",
                    profile_manager->active_profile_id().c_str(),
                    profile_manager->profile_ids().size(),
                    profile_manager->active_records().size());
    }

    try {
        Application application{errors,
                                std::move(*window),
                                std::move(sources),
                                std::move(settings),
                                std::move(*profile_manager),
                                std::move(game_paths),
                                scripts_directory.as_view(),
                                settings_path.as_view(),
                                position_path.as_view(),
                                benchmark ? RunMode::Benchmark : RunMode::Play};

        application.run(args);
        return std::nullopt;
    } catch (std::exception const& error) {
        return errors.fatal(UnexpectedException, error.what());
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
