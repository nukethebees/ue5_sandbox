#include "app/application.h"

#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/engine.h"
#include "app/game_paths.h"
#include "app/window.h"
#include <ioj/constrained_numbers.h>
#include <ioj/duration.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/gpu_device.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_system.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/observer_speed.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/authoring/script_file.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/paths.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/profiling/executable_lifetime.h>
#include <ioj/profiling/scope.h>
#include <ioj/require.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/window_position.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/levels/simulation_frame_events.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/vulkan.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

namespace ioj {
namespace {
auto capped_elapsed_seconds(std::chrono::steady_clock::time_point& previous) -> double {
    auto const now{std::chrono::steady_clock::now()};
    return std::min(0.1, std::chrono::duration<double>{now - std::exchange(previous, now)}.count());
}

auto input_context(sim::LevelSim const& simulation, levels::ControlContext context)
    -> InputContext {
    if (context == levels::ControlContext::Observer) {
        return InputContext::Observer;
    }

    if (context == levels::ControlContext::Player) {
        auto const* ship{simulation.player_ship_simulation()};
        if (ship && ship->is_alive(simulation.entity_tables())) {
            return InputContext::Gameplay;
        }
    }

    return InputContext::Inactive;
}

auto select_level(FileManager& files,
                  ApplicationErrors& errors_,
                  std::string_view input,
                  std::string_view project,
                  bool benchmark) -> std::expected<std::string_view, ErrorHandle> {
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
                return std::unexpected{errors_.add_file_error(input, file.error())};
            }
        }

        selected = files.register_path(paths::join(project, input, joined));
        file = files.open_read(selected);
    }

    if (!file) {
        return std::unexpected{errors_.add_file_error(files.path(selected), file.error())};
    }

    FrameArray<char> buffer;
    auto const path{absolute_path(files.path(selected), buffer)};
    if (!path) {
        return std::unexpected{errors_.add_file_error(files.path(selected), path.error())};
    }

    return files.path(files.register_path(*path));
}

}

auto Application::dispatch_command() noexcept -> CommandDispatchResult {
    assert(commands_.have_outstanding_commands());

    auto const cmds{commands_.remaining_commands()};
    auto const launches{commands_.launch_requests()};

    auto const cmd{cmds[0]};

    switch (cmd.kind()) {
        case ApplicationCommandKind::ToggleFullscreen: {
            commands_.consume(1);
            return CommandDispatchResult::make_continue();
        }
        case ApplicationCommandKind::SynchronizeResize: {
            commands_.consume(1);
            return CommandDispatchResult::make_continue();
        }
        case ApplicationCommandKind::Quit: {
            commands_.consume(1);
            return CommandDispatchResult::make_quit();
        }

        case ApplicationCommandKind::LaunchLevel: {
            auto const level_request_idx{cmd.launch_level()};
            auto const& request{launches[level_request_idx]};

            auto& files{sources_.files()};
            auto const input_level{strings_.view(request.level_path)};

            auto const path{select_level(files,
                                         errors_,
                                         input_level,
                                         files.path(game_paths_.project_directory),
                                         cli_args_.command == CliCommand::Benchmark)};
            if (!path) {
                commands_.consume(1);
                return CommandDispatchResult::make_quit();
            }

            auto ast{levels::authoring::read_script_file(
                sources_, *path, std::nullopt, "level-definition")};

            constexpr auto max_levels{
                static_cast<std::uint32_t>(std::numeric_limits<std::uint16_t>::max())};

            auto const n_levels{level_definitions_.size()};

            require(n_levels < max_levels, "Check can fit a new level");

            level_definitions_.push_back(levels::authoring::parse_level(ast, ast.root, strings_));

            commands_.consume(1);

            return CommandDispatchResult::make_launch_level(static_cast<std::uint16_t>(n_levels));
        }
    }

    return CommandDispatchResult::make_continue();
}

void Application::queue_level(LaunchRequest request) noexcept {
    commands_.add_command(std::move(request));
}

auto Application::run(int argc, char** argv) noexcept -> int {
    auto cleanup{[&](int const ec) -> int {
        errors_.report();
        return errors_.has_fatal() ? 1 : ec;
    }};

    if (auto const ec{run_setup(argc, argv)}; ec) {
        return cleanup(ec);
    }

    if (auto const ec{main_loop()}) {
        return cleanup(ec);
    }

    return cleanup(0);
}

auto Application::main_loop() noexcept -> int {
    while (commands_.have_outstanding_commands()) {
        using Kind = CommandDispatchResultKind;
        auto const cmd{dispatch_command()};

        switch (cmd.kind()) {
            case Kind::Quit:
                return 0;
            case Kind::Continue:
                break;
            case Kind::LaunchLevel: {
                auto const level_idx{cmd.launch_level()};
                auto const& level{level_definitions_[level_idx]};
                run_level(level);
                break;
            }
            default:
                break;
        }
    }

    return 0;
}

auto Application::run_setup(int argc, char** argv) noexcept -> int {
    {
        auto cli_args{parse_cli_args(argc, argv, strings_)};
        if (!cli_args) {
            return cli_args.error();
        }
        cli_args_ = std::move(*cli_args);
    }

    profiling::ExecutableLifetime const profiler{cli_args_.profiling};

    auto& files{sources_.files()};
    if (auto err{game_paths_.create(strings_, files, errors_, cli_args_)}) {
        return 1;
    }

    auto const preferences{game_paths_.preferences_path};
    if (cli_args_.command == CliCommand::Reset) {
        if (auto result{files.remove_file(preferences)}; !result) {
            errors_.add_file_error(files.path(preferences), result.error());
            return 1;
        }
        return 0;
    }

    auto const input_level{strings_.view(cli_args_.get_level())};
    if (!input_level.empty()) {
        queue_level(LaunchRequest{cli_args_.get_level(), {}, Duration::make(100.0)});
    }

    if (cli_args_.launch_display_mode != LaunchDisplayMode::Headless) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            errors_.fatal(ApplicationErrorKind::SdlError, SDL_GetError());
            return 1;
        }

        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            errors_.fatal(ApplicationErrorKind::SdlError, SDL_GetError());
            return 1;
        }

        auto requested_mode{cli_args_.launch_display_mode};
        if (!requested_mode && cli_args_.initial_window_position != WindowPosition{}) {
            requested_mode = LaunchDisplayMode::Windowed;
        }

        auto window{Window::create()};
        auto const desktop{window.desktop_resolution()};

        PlayerSettings settings;
        settings.load(sources_,
                      files.path(game_paths_.scripts_directory),
                      game_paths_.preferences_path,
                      desktop,
                      requested_mode);

        if (auto display{initial_display(
                requested_mode, cli_args_.initial_window_size, settings.display())}) {
            if (display->mode == GameWindowMode::Windowed &&
                cli_args_.initial_window_position != WindowPosition{}) {
                window.set_position(cli_args_.initial_window_position);
            }

            settings.set_running_display(window.configure(*display));
        }

        Uint32 count{};
        auto const names{SDL_Vulkan_GetInstanceExtensions(&count)};
        require(names != nullptr, SDL_GetError());

        FrameArray<char const*> extensions;
        for (Uint32 i{}; i < count; ++i) {
            extensions.push_back(names[i]);
        }
        extensions.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
        gpu_instance_ = GpuInstance{extensions.view()};

        WindowSurface surface{gpu_instance_.handle(), window};

        presentation_.emplace(std::move(window), std::move(settings), std::move(surface));
    } else {
        gpu_instance_ = GpuInstance{GpuInstance::ExtensionsView{}};
    }

    auto const physical_device{select_physical_device(gpu_instance_.handle())};
    require(physical_device != nullptr, "No discrete Vulkan GPU found");

    auto const surface{presentation_ ? presentation_->surface.handle() : nullptr};
    auto const queue_family{find_queue_family(physical_device, surface)};
    require(queue_family.has_value(), "Selected GPU has no suitable queue family");

    gpu_device_.create(physical_device, *queue_family, surface);

    if (surface) {
        VkPhysicalDeviceSurfaceInfo2KHR const surface_info{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR,
            .pNext = nullptr,
            .surface = surface,
        };

        VkSurfaceCapabilities2KHR capabilities{
            .sType = VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR,
            .pNext = nullptr,
            .surfaceCapabilities = {},
        };

        vk_require(vkGetPhysicalDeviceSurfaceCapabilities2KHR(
                       physical_device, &surface_info, &capabilities),
                   "Failed to query Vulkan surface capabilities");

        auto const& caps{capabilities.surfaceCapabilities};
        require(caps.currentExtent.width != 0 && caps.currentExtent.height != 0,
                "Cannot create a swapchain for a zero-sized window");

        VkSurfaceFormat2KHR surface_format{
            .sType = VK_STRUCTURE_TYPE_SURFACE_FORMAT_2_KHR,
            .pNext = nullptr,
            .surfaceFormat = {},
        };

        std::uint32_t format_count{1};
        {
            auto const result{vkGetPhysicalDeviceSurfaceFormats2KHR(
                physical_device, &surface_info, &format_count, &surface_format)};

            require((result == VK_SUCCESS || result == VK_INCOMPLETE) && format_count == 1,
                    "Failed to retrieve a Vulkan surface format");
        }

        VkSwapchainCreateInfoKHR swapchain_info{};
        swapchain_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        swapchain_info.surface = surface;
        swapchain_info.minImageCount = capabilities.surfaceCapabilities.minImageCount;
        swapchain_info.imageFormat = surface_format.surfaceFormat.format;
        swapchain_info.imageColorSpace = surface_format.surfaceFormat.colorSpace;
        swapchain_info.imageExtent = caps.currentExtent;
        swapchain_info.imageArrayLayers = 1;
        swapchain_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        swapchain_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        swapchain_info.preTransform = caps.currentTransform;
        swapchain_info.compositeAlpha =
            static_cast<VkCompositeAlphaFlagBitsKHR>(std::bit_floor(caps.supportedCompositeAlpha));
        swapchain_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        swapchain_info.clipped = VK_TRUE;

        presentation_->renderer = Renderer{gpu_device_.handle(), *queue_family, swapchain_info};
    }

    return 0;
}

void Application::run_level(levels::LevelDefinition const& definition) noexcept {
    if (presentation_) {
        presentation_->window.show(presentation_->settings);
    }

    auto const benchmark{cli_args_.command == CliCommand::Benchmark};
    levels::LaunchOptions options;
    if (cli_args_.command == CliCommand::Observe) {
        options.observer_camera = cli_args_.observe.camera;
    } else if (benchmark && !definition.camera()) {
        options.observer_camera = levels::ObserverCameraPose{};
    }

    if (options.observer_camera || definition.camera()) {
        options.control_context = levels::ControlContext::Observer;
    }

    if (benchmark) {
        options.requested_time_scale =
            levels::launch::TimeScale::make(cli_args_.benchmark.game_speed);
    }

    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
    };
    auto built{sim::make_level_simulation_init_data(definition, sim::LevelSimInitData{}, timing)};
    std::optional<sim::LevelResult> result;
    sim::LevelSim simulation{std::move(built), result};
    if (result) {
        return;
    }

    if (benchmark) {
        auto const ticks{levels::compile_timer_duration(
            Duration::make(cli_args_.benchmark.simulated_seconds), simulation.clock().tick_rate())};
        simulation.queue_level_end(ticks);
    }

    if (presentation_) {
        presentation_->input.set_camera_lock(benchmark);
        presentation_->systems.initialize(
            definition,
            options,
            simulation,
            initial_observer_speed(presentation_->settings.application().observer));
    }

    if (benchmark || !presentation_ || !presentation_->settings.application().start_levels_paused) {
        simulation.start();
    }

    if (presentation_) {
        auto previous_input{std::chrono::steady_clock::now()};
        auto previous_frame{previous_input};

        while (!result) {
            IOJ_PROFILE_SCOPE("Application::run::frame");

            if (commands_.have_outstanding_commands()) {
                auto const cmd{dispatch_command()};
                if (cmd.kind() == CommandDispatchResultKind::Quit) {
                    break;
                }
            }

            if (!presentation_->process_input(
                    capped_elapsed_seconds(previous_input), simulation, options.control_context)) {
                result = simulation.stop_run(sim::RunOutcome::make_quit());
                return;
            }

            auto const seconds{capped_elapsed_seconds(previous_frame)};
            result = simulation.advance(seconds);

            auto const visual_seconds{simulation.state() == sim::LevelState::Running ||
                                              !simulation.frame_events().ticks.empty()
                                          ? seconds
                                          : 0.0};

            presentation_->systems.update(simulation, visual_seconds);
            presentation_->renderer.draw_frame(gpu_device_.queue());
        }
    } else {
        auto const seconds{simulation.clock().tick_period()};
        while (!result) {
            IOJ_PROFILE_SCOPE("Application::run::frame");

            if (commands_.have_outstanding_commands()) {
                auto const cmd{dispatch_command()};
                if (cmd.kind() == CommandDispatchResultKind::Quit) {
                    break;
                }
            }

            result = simulation.advance(seconds);
        }
    }
}

auto Presentation::process_input(double seconds,
                                 sim::LevelSim& simulation,
                                 levels::ControlContext context) noexcept -> bool {
    IOJ_PROFILE_SCOPE("Presentation::process_input");
    auto& sdl_window{*window.sdl_window()};
    auto const events{input.poll(sdl_window, devices)};
    if (events.close_requested() || level_abort_requested(sdl_window, devices)) {
        return false;
    }

    if (events.viewport_changed()) {
        window.synchronize_resize(settings);
    }

    auto const route{input_context(simulation, context)};
    auto const& controls{settings.applied().controls};
    input.synchronize(sdl_window, devices, route, controls);
    input.map_pending_events(devices, controls);
    for (auto action : input.commands()) {
        using enum host::PlayerAction;
        switch (action) {
            case ToggleFullscreen:
                window.toggle_fullscreen();
                window.synchronize_resize(settings);
                break;
            case ToggleSimulationPause:
                switch (simulation.requested_state()) {
                    case sim::LevelState::Running:
                        simulation.pause();
                        break;
                    case sim::LevelState::Paused:
                        simulation.resume();
                        break;
                    case sim::LevelState::Uninitialised:
                    case sim::LevelState::Stopped:
                        break;
                }
                break;
            case ToggleCameraLock:
                input.toggle_camera_lock();
                break;
        }
    }

    if (route == InputContext::Observer) {
        systems.advance_camera(input.observer_input(), seconds);
    } else if (route == InputContext::Gameplay) {
        simulation.append_player_input(input.ship_input());
    }

    return true;
}
}
