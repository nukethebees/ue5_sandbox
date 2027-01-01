#pragma once

#include "application_command_manager.h"
#include "application_error.h"
#include "application_errors.h"
#include "cli_args.h"
#include "command_dispatch_result.h"
#include "game_paths.h"
#include "window.h"
#include "window_surface.h"
#include <ioj/gpu_device.h>
#include <ioj/gpu_instance.h>
#include <ioj/input/input_system.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/level_definition.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/renderer.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/strings.h>

#include <expected>
#include <optional>
#include <utility>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif

namespace ioj {
class ApplicationErrors;
struct CliArgs;
class GamePaths;

struct Presentation {
    Window window{};
    PlayerSettings settings{};
    WindowSurface surface{};
    Renderer renderer{};
    PhysicalInputSystem devices{*window.sdl_window()};
    InputSystem input{settings.application().observer};
    presentation::LevelPresentationSystems systems{};

    auto process_input(double seconds,
                       sim::LevelSim& simulation,
                       levels::ControlContext context) noexcept -> bool;
};

class Application {
  public:
    Application() = default;

    auto run(int argc, char** argv) noexcept -> int;
  private:
    auto run_setup(int argc, char** argv) noexcept -> int;

    void queue_level(LaunchRequest request) noexcept;
    void run_level(levels::LevelDefinition const& definition) noexcept;
    auto main_loop() noexcept -> int;

    auto dispatch_command() noexcept -> CommandDispatchResult;

    GamePaths game_paths_{};
    s7::S7Sources sources_;
    Strings strings_{};
    ApplicationErrors errors_{strings_};
    CliArgs cli_args_{};
    ApplicationCommandManager commands_;
    VirtualArray<levels::LevelDefinition> level_definitions_;

    // GPU
    GpuInstance gpu_instance_;
    [[maybe_unused]] GpuDevice gpu_device_;

    std::optional<Presentation> presentation_;
};
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
